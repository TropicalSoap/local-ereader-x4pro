#include "ReaderActivity.h"

#include <Epub/blocks/ImageBlock.h>
#include <FontCacheManager.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Memory.h>
#include <SyncPrompt.h>

#include <algorithm>

#include "BookStatusSd.h"
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "EpubReaderActivity.h"
#include "ReaderUtils.h"
#include "ReadingLog.h"
#include "RecentBooksStore.h"
#include "SdCardFontSystem.h"
#include "SyncSpotsSd.h"
#include "activities/util/ConfirmationActivity.h"
#ifdef FREEINK_BLE_SYNC
#include "sync/BleSyncSession.h"
#endif
#include "TxtReaderActivity.h"
#include "XtcReaderActivity.h"
#include "components/AureliusHud.h"
#include "util/BootGuard.h"
#include "util/TaskWatchdog.h"

ReaderActivity::ReaderActivity(const char* name, GfxRenderer& renderer, MappedInputManager& mappedInput,
                               std::string bookPath, const bool allowFastInitialRefresh)
    : Activity(name, renderer, mappedInput), bookPath(std::move(bookPath)) {
  if (allowFastInitialRefresh) {
    const int refreshFrequency = SETTINGS.getRefreshFrequency();
    pagesUntilFullRefresh = refreshFrequency > 1 ? refreshFrequency : 2;
  }
}

std::unique_ptr<ReaderActivity> ReaderActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                       std::string path, const bool allowFastInitialRefresh) {
  // ActivityManager requires heap ownership; each branch allocates exactly one screen-lifetime object.
  std::unique_ptr<ReaderActivity> activity;
  if (FsHelpers::hasXtcExtension(path)) {
    activity = makeUniqueNoThrow<XtcReaderActivity>(renderer, mappedInput, std::move(path), allowFastInitialRefresh);
  } else if (FsHelpers::hasTxtExtension(path) || FsHelpers::hasMarkdownExtension(path)) {
    activity = makeUniqueNoThrow<TxtReaderActivity>(renderer, mappedInput, std::move(path), allowFastInitialRefresh);
  } else {
    activity = makeUniqueNoThrow<EpubReaderActivity>(renderer, mappedInput, std::move(path), allowFastInitialRefresh);
  }

  if (!activity) {
    LOG_ERR("READER", "OOM: reader activity");
  }
  return activity;
}

void ReaderActivity::applyInitialOrientation() { ReaderUtils::applyOrientation(renderer, SETTINGS.orientation); }

void ReaderActivity::disableFastInitialRefresh() { pagesUntilFullRefresh = 0; }

void ReaderActivity::onEnter() {
  Activity::onEnter();

  if (!Storage.exists(bookPath.c_str())) {
    LOG_ERR("READER", "File does not exist: %s", bookPath.c_str());
    finish();
    return;
  }

  sdFontSystem.ensureLoaded(renderer);
  applyInitialOrientation();

  if (!loadBook()) {
    finish();
    return;
  }

  APP_STATE.openEpubPath = bookPath;
  APP_STATE.saveToFile();
  RECENT_BOOKS.addBook(bookPath, getBookTitle(), getBookAuthor(), getBookThumbBmpPath());
  // Recents → open always does loadBook + pruneMissing + two JSON writes in
  // this same loop() turn. Pet after addBook so that tail cannot trip WDT.
  resetTaskWatchdogIfSubscribed();
  requestUpdate();
}

void ReaderActivity::onExit() {
  Activity::onExit();
  READING_LOG.flush();
  // Page turns only save the recents percent every few points; save the rest
  // now (this also runs on the way to sleep).
  RECENT_BOOKS.flushProgress();
  // Library filters: this book's percent, saved once on close (not per page).
  for (const auto& b : RECENT_BOOKS.getBooks()) {
    if (b.path == bookPath) {
      BookStatusSd::noteClose(bookPath, b.progressPercent);
      break;
    }
  }
  // Shared sync vault: the spot noted while reading goes to spots.jsonl once.
  SyncSpotsSd::flush();

  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  APP_STATE.readerActivityLoadCount = 0;
  APP_STATE.saveToFile();

  endOfBookOptions.reset();
  endOfBookOptionsReady.store(false, std::memory_order_release);

  // Drop page-image RAM and SD-font tables before the next book's loadBook
  // runs in this same loop() turn (see ActivityManager replace).
  ImageBlock::setExtractor(nullptr, nullptr);
  ImageBlock::releaseRenderCache();
  if (auto* fcm = renderer.getFontCacheManager()) {
    fcm->releaseSdFontCaches();
  }
  resetTaskWatchdogIfSubscribed();
}

bool ReaderActivity::handleBackNavigation() {
  return ReaderUtils::handleBackNavigation(mappedInput, activityManager, bookPath.c_str(),
                                           {this, [](void* ctx) { static_cast<ReaderActivity*>(ctx)->onGoHome(); }});
}

void ReaderActivity::clearEndOfBookOptionsIfNeeded() {
  if (isAtEndOfBook() || !endOfBookOptionsReady.load(std::memory_order_acquire)) return;

  RenderLock lock(*this);
  endOfBookOptionsReady.store(false, std::memory_order_release);
  endOfBookOptions.reset();
}

bool ReaderActivity::endOfBookMenuActive() const {
  return isAtEndOfBook() && endOfBookOptionsReady.load(std::memory_order_acquire) && endOfBookOptions->menuActive();
}

bool ReaderActivity::handleEndOfBookMenu(const bool suppressConfirmRelease) {
  if (suppressConfirmRelease || !endOfBookMenuActive()) {
    return false;
  }

  std::string openPath;
  switch (endOfBookOptions->handleMenuInput(mappedInput, &openPath)) {
    case EndOfBookOptions::Action::OpenBook:
      activityManager.goToReader(openPath);
      return true;
    case EndOfBookOptions::Action::GoHome:
      onGoHome();
      return true;
    case EndOfBookOptions::Action::LastPage:
      onReturnFromEndOfBook();
      requestUpdate();
      return true;
    case EndOfBookOptions::Action::OpenGoals:
      activityManager.goToHabits();
      return true;
    case EndOfBookOptions::Action::MoreBooks:
      activityManager.goToLibrary();
      return true;
    case EndOfBookOptions::Action::Redraw:
      requestUpdate();
      return true;
    case EndOfBookOptions::Action::None:
      return false;
  }

  return false;
}

bool ReaderActivity::handleEndOfBookPageTurn(const bool prevTriggered, const bool nextTriggered) {
  if (!isAtEndOfBook()) return false;

  if (endOfBookOptionsReady.load(std::memory_order_acquire) && endOfBookOptions->menuActive()) {
    return true;
  }
  if (nextTriggered) {
    onGoHome();
  } else if (prevTriggered) {
    onReturnFromEndOfBook();
    requestUpdate();
  }
  return true;
}

void ReaderActivity::maybeAskPhoneJump() {
#ifdef FREEINK_BLE_SYNC
  if (!SETTINGS.bleSync) return;
  const uint32_t gen = SyncSpotsSd::remoteGen();
  if (gen == syncGenSeen) return;
  double localPct = 0;
  if (!syncSpotNow(localPct)) return;  // not laid out yet: ask on a later loop
  syncGenSeen = gen;
  SyncVault::Spot spot;
  if (!SyncSpotsSd::phoneAheadFor(bookPath, localPct, spot)) return;
  std::string note = BleSyncSession::syncedAgo();
  if (note.empty()) note = tr(STR_SYNC_FROM_PHONE);
  // Stay is first and focused: a stray press never moves the reader.
  auto ask = std::make_unique<ConfirmationActivity>(renderer, mappedInput, SyncPrompt::jumpQuestion(spot.pct), note,
                                                    tr(STR_SYNC_STAY), tr(STR_SYNC_JUMP));
  startActivityForResult(std::move(ask), [this, spot](const ActivityResult& result) {
    if (!result.isCancelled) syncJumpTo(spot);
    requestUpdate();
  });
#endif
}

void ReaderActivity::loop() {
  READING_LOG.maybeFlush();
  maybeAskPhoneJump();
  clearEndOfBookOptionsIfNeeded();
  if (handleEndOfBookMenu()) return;
  if (handleFormatInput()) return;
  if (handleBackNavigation()) return;

  const auto touch = ReaderUtils::detectTouchPageTurn(renderer, mappedInput);
  auto [prevTriggered, nextTriggered, fromTilt] = ReaderUtils::detectPageTurn(mappedInput);
  prevTriggered = prevTriggered || touch.prev;
  nextTriggered = nextTriggered || touch.next;
  if (!prevTriggered && !nextTriggered) return;
  if (handleEndOfBookPageTurn(prevTriggered, nextTriggered)) return;

  const unsigned long heldMs = (touch.prev || touch.next) ? touch.heldMs : mappedInput.getHeldTime();
  const bool skip =
      !fromTilt && SETTINGS.longPressButtonBehavior == SETTINGS.CHAPTER_SKIP && heldMs >= ReaderUtils::SKIP_HOLD_MS;

  if (prevTriggered) {
    if (skip) {
      if (skipPages(-10)) syncGoalProgress();
    } else {
      pageTurn(false);
    }
  } else {
    if (skip) {
      if (skipPages(10)) syncGoalProgress();
    } else {
      pageTurn(true);
    }
  }
  requestUpdate();
}

void ReaderActivity::render(RenderLock&&) {
  if (isAtEndOfBook()) {
    if (!endOfBookOptions) {
      endOfBookOptions = makeUniqueNoThrow<EndOfBookOptions>(renderer);
      if (!endOfBookOptions) LOG_ERR("READER", "OOM: EndOfBookOptions");
    }
    const bool hud = AureliusHud::active();
    const bool firstEndRender = hud && endOfBookOptions && !endOfBookOptions->hasRendered();
    if (hud) {
      renderer.clearScreen(AureliusHud::clearByte());
    } else {
      renderer.clearScreen();
    }
    if (endOfBookOptions) {
      endOfBookOptions->loadOnce(bookPath, getBookTitle(), getBookAuthor());
      // Release-publish AFTER loadOnce() so the main task's acquire load can't
      // observe an object whose names/selector are still being populated.
      endOfBookOptionsReady.store(true, std::memory_order_release);
      endOfBookOptions->render(renderer, mappedInput);
    }
    renderer.displayBuffer(hud ? (firstEndRender ? AureliusHud::firstFrameRefresh() : AureliusHud::moveRefresh())
                               : HalDisplay::FAST_REFRESH);
    onEndOfBookRendered();
    BootGuard::noteSettled(bookPath);
    return;
  }

  renderBook();
  BootGuard::noteSettled(bookPath);
}

bool ReaderActivity::handleForcedRefresh() {
  {
    RenderLock lock(*this);
    pagesUntilFullRefresh = 1;
    forcedRefreshPending = true;
  }
  requestUpdate();
  return true;
}
