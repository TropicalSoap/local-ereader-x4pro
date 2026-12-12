#include "EndOfBookOptions.h"

#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <I18n.h>

#include "CrossPointSettings.h"
#include "ReaderUtils.h"
// ReaderUtils.h pulls in ActivityManager.h, which only forward-declares Activity while holding
// std::unique_ptr<Activity> members. Destroying that unique_ptr needs the complete type, so the
// definition must be visible here.
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <Memory.h>
#include <ReadingCalendar.h>

#include "EndOfBookStampLayout.h"
#include "ReadingLog.h"
#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "components/AureliusHud.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/ButtonNavigator.h"
#include "util/NextBookFinder.h"

namespace fui = freeink::ui;

namespace {
constexpr fui::ActionId ACTION_ROW = 1;

// Display name without the file extension, mirroring the file browser rows
std::string displayName(const std::string& filename) {
  const auto pos = filename.rfind('.');
  return filename.substr(0, pos);
}
}  // namespace

EndOfBookOptions::EndOfBookOptions(GfxRenderer& renderer) : UiAppHost(renderer), renderer(renderer) {}

void EndOfBookOptions::loadOnce(const std::string& currentBookPath, const std::string& title,
                                const std::string& author) {
  if (isLoaded.load(std::memory_order_acquire)) {
    return;
  }
  folder = FsHelpers::extractFolderPath(currentBookPath);
  names = NextBookFinder::findNextBooks(currentBookPath, MAX_SUGGESTIONS);
  bookTitle = title.empty() ? NextBookFinder::displayStem(currentBookPath) : title;
  bookAuthor = author;

  // Resolve next book display label ("Title  -  Author" when in recents, else filename stem).
  nextBookLabel.clear();
  if (!names.empty()) {
    const std::string nextPath = fullPath(0);
    for (const auto& b : RECENT_BOOKS.getBooks()) {
      if (b.path == nextPath && !b.title.empty()) {
        nextBookLabel = b.author.empty() ? b.title : (b.title + "  -  " + b.author);
        break;
      }
    }
    if (nextBookLabel.empty()) {
      struct IndexLookup {
        library::LibraryIndexFile index;
        library::ClixRecord record;
      };
      auto lookup = makeUniqueNoThrow<IndexLookup>();
      if (lookup && !library::isLibraryIndexDirty() && lookup->index.open(library::libraryIndexPath())) {
        library::BookIdentity id{};
        id.pathHash = library::clixPathHash(nextPath.data(), nextPath.size());
        id.fileSize = 0;
        uint16_t ascRow = 0xFFFF;
        if (lookup->index.recentRowsFor(&id, 1, &ascRow) && ascRow != 0xFFFF &&
            lookup->index.readRecord(lookup->index.ordinalForRow(library::SortOrder::RecentAsc, ascRow),
                                     lookup->record)) {
          std::string t;
          std::string a;
          if (lookup->index.readTitle(lookup->record, t) && !t.empty()) {
            lookup->index.readAuthor(lookup->record, a);
            nextBookLabel = a.empty() ? t : (t + "  -  " + a);
          }
        }
      }
    }
    if (nextBookLabel.empty()) {
      nextBookLabel = NextBookFinder::displayStem(names[0]);
    }
  }

  // Count finished books (ensuring the book just completed counts at least once).
  int done = 0;
  bool currentCounted = false;
  for (const auto& b : RECENT_BOOKS.getBooks()) {
    if (b.path == currentBookPath) {
      ++done;
      currentCounted = true;
    } else if (b.progressPercent >= 100) {
      ++done;
    }
  }
  if (!currentCounted) ++done;
  finishedBooks = done;

  streakDays = 0;
  uint32_t today = 0;
  if (READING_LOG.currentYmd(today)) {
    const auto& days = READING_LOG.getDays();
    streakDays = ReadingCalendar::readingStreak(today, days.data(), static_cast<int>(days.size()));
  }

  selector.store(0, std::memory_order_relaxed);
  if (!AureliusHud::active() && !names.empty()) {
    // One-time app setup on the render task, before the first render/route.
    resetUi();
    app.on(ACTION_ROW, &EndOfBookOptions::onRowEvent, this);
    app.setScreen(&EndOfBookOptions::listScreen, this);
    buildRowItems();
  }
  // Release-publish so the main task, which gates all access on isLoaded, never
  // observes a partially built list (rowItems/rowLabels included)
  isLoaded.store(true, std::memory_order_release);
}

// Populates rowLabels/rowItems from names + the trailing "Home" row. Called
// once here since names never changes after loadOnce() completes.
void EndOfBookOptions::buildRowItems() {
  rowCount = 0;
  for (const auto& name : names) {
    if (rowCount >= MAX_ROWS) break;
    rowLabels[rowCount] = displayName(name);
    fui::ListItem item;
    item.label = rowLabels[rowCount].c_str();
    item.actionValue = static_cast<int16_t>(rowCount);
    rowItems[rowCount] = item;
    rowCount++;
  }
  if (rowCount < MAX_ROWS) {
    rowLabels[rowCount] = tr(STR_EOB_HOME);
    fui::ListItem item;
    item.label = rowLabels[rowCount].c_str();
    item.actionValue = static_cast<int16_t>(rowCount);
    rowItems[rowCount] = item;
    rowCount++;
  }
}

bool EndOfBookOptions::menuActive() const {
  return isLoaded.load(std::memory_order_acquire) && (AureliusHud::active() || !names.empty());
}

std::string EndOfBookOptions::fullPath(const size_t index) const {
  if (index >= names.size()) {
    return {};
  }
  return folder == "/" ? "/" + names[index] : folder + "/" + names[index];
}

void EndOfBookOptions::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<EndOfBookOptions*>(user);
  if (event.value < 0 || event.value > static_cast<int16_t>(self->names.size())) return;
  self->selector.store(event.value, std::memory_order_relaxed);
  // The tapped row leaves this screen (open book or home); a lingering flash
  // would gray an unrelated element on the next render.
  self->app.clearTapFlash();
  self->tappedRow = event.value;
}

EndOfBookOptions::Action EndOfBookOptions::handleStampInput(const MappedInputManager& input, std::string* openPath) {
  const bool hasNext = !names.empty();
  const int count = EndOfBookStamp::targetCount(hasNext);

  auto activateTarget = [&](EndOfBookStamp::Target t) -> Action {
    switch (t) {
      case EndOfBookStamp::Target::NextBook:
        if (openPath && hasNext) *openPath = fullPath(0);
        return hasNext ? Action::OpenBook : Action::None;
      case EndOfBookStamp::Target::Library:
        return Action::GoHome;
      case EndOfBookStamp::Target::Goals:
        return Action::OpenGoals;
      case EndOfBookStamp::Target::MoreBooks:
        return Action::MoreBooks;
      case EndOfBookStamp::Target::None:
        return Action::None;
    }
    return Action::None;
  };

  int tx = 0;
  int ty = 0;
  if (input.wasScreenTapped(tx, ty)) {
    const auto lay =
        EndOfBookStamp::computeLayout(renderer.getScreenWidth(), renderer.getScreenHeight(), !bookAuthor.empty());
    const auto hit = EndOfBookStamp::hitTest(lay, hasNext, tx, ty);
    if (hit != EndOfBookStamp::Target::None) {
      const int idx = EndOfBookStamp::indexForTarget(hit, hasNext);
      if (idx >= 0) selector.store(idx, std::memory_order_relaxed);
      return activateTarget(hit);
    }
  }

  const int selectedIndex = selector.load(std::memory_order_relaxed);
  if (input.wasReleased(MappedInputManager::Button::Confirm)) {
    return activateTarget(EndOfBookStamp::targetForIndex(selectedIndex, hasNext));
  }

  if (input.wasReleased(MappedInputManager::Button::Back) && input.getHeldTime() < ReaderUtils::GO_HOME_MS) {
    return Action::LastPage;
  }

  const bool usePress = SETTINGS.longPressButtonBehavior == CrossPointSettings::OFF;
  const auto triggered = [&](const MappedInputManager::Button button) {
    return usePress ? input.wasPressed(button) : input.wasReleased(button);
  };
  if (triggered(MappedInputManager::Button::NavPrevious)) {
    selector.store(ButtonNavigator::previousIndex(selectedIndex, count), std::memory_order_relaxed);
    return Action::Redraw;
  }
  if (triggered(MappedInputManager::Button::NavNext)) {
    selector.store(ButtonNavigator::nextIndex(selectedIndex, count), std::memory_order_relaxed);
    return Action::Redraw;
  }
  return Action::None;
}

EndOfBookOptions::Action EndOfBookOptions::handleMenuInput(const MappedInputManager& input, std::string* openPath) {
  if (AureliusHud::active()) {
    return handleStampInput(input, openPath);
  }
  // Touch goes through the FreeInkApp: render() registered the row hit rects;
  // route the snapshot and let onRowEvent record the tapped row.
  tappedRow = -1;
  const auto route = routeTouch(input);
  // cppcheck can't see that route() dispatches into onRowEvent (registered via
  // app.on(ACTION_ROW, ...)), which sets tappedRow, so it flags this as always false.
  // cppcheck-suppress knownConditionTrueFalse
  if (route && tappedRow >= 0) {
    if (tappedRow < static_cast<int>(names.size())) {
      if (openPath) {
        *openPath = fullPath(tappedRow);
      }
      return Action::OpenBook;
    }
    return Action::GoHome;  // "Home" row tapped
  }
  if (route.routed && app.invalidated()) {
    return Action::Redraw;
  }

  const int selectedIndex = selector.load(std::memory_order_relaxed);
  if (input.wasReleased(MappedInputManager::Button::Confirm)) {
    if (selectedIndex < static_cast<int>(names.size())) {
      if (openPath) {
        *openPath = fullPath(selectedIndex);
      }
      return Action::OpenBook;
    }
    return Action::GoHome;  // "Home" entry selected
  }

  // Short-press Back returns to the last page; a long press falls through to the
  // reader's own handler (file browser). Home is reached through the list's Home entry.
  if (input.wasReleased(MappedInputManager::Button::Back) && input.getHeldTime() < ReaderUtils::GO_HOME_MS) {
    return Action::LastPage;
  }

  // Selection movement on the standard list navigation buttons (side Up/Down plus front
  // Left/Right, orientation swap included). It follows the reader's page-turn semantics
  // (press-triggered by default, release-triggered when a long-press behavior is
  // configured, same rule as ReaderUtils::detectPageTurn). This matters on entry: with
  // press-triggered turns, the press that turned the final page already fired in the
  // reader, and its release must not double-fire into this menu.
  const bool usePress = SETTINGS.longPressButtonBehavior == CrossPointSettings::OFF;
  const auto triggered = [&](const MappedInputManager::Button button) {
    return usePress ? input.wasPressed(button) : input.wasReleased(button);
  };
  const int itemCount = static_cast<int>(names.size()) + 1;  // + "Home" entry
  if (triggered(MappedInputManager::Button::NavPrevious)) {
    selector.store(ButtonNavigator::previousIndex(selectedIndex, itemCount), std::memory_order_relaxed);
    return Action::Redraw;
  }
  if (triggered(MappedInputManager::Button::NavNext)) {
    selector.store(ButtonNavigator::nextIndex(selectedIndex, itemCount), std::memory_order_relaxed);
    return Action::Redraw;
  }
  return Action::None;
}

void EndOfBookOptions::listScreen(UiScreen& screen, void* user) {
  static_cast<EndOfBookOptions*>(user)->buildListScreen(screen);
}

void EndOfBookOptions::buildListScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  // Same layout math as render(): the list band starts under the title/subtitle it
  // draws, and stops above the button hints (the safe-area bottom edge).
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int titleY = safe.y + safe.height / 8;
  const int subtitleY = titleY + renderer.getLineHeight(UI_12_FONT_ID) + metrics.verticalSpacing;
  const int listTop = subtitleY + renderer.getLineHeight(UI_10_FONT_ID) + metrics.verticalSpacing * 2;
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(listTop), static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.verticalSpacing),
      static_cast<int16_t>(safe.x)});

  // rowLabels/rowItems were built once in loadOnce() (see buildRowItems())
  // and reused here on every repaint.
  fui::ListProps props;
  props.items = rowItems;
  props.count = static_cast<uint16_t>(rowCount);
  props.selectedIndex = static_cast<int16_t>(selector.load(std::memory_order_relaxed));
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in handleMenuInput()
  screen.list(props);
}

void EndOfBookOptions::renderStamp(GfxRenderer& renderer) {
  const int w = renderer.getScreenWidth();
  const int h = renderer.getScreenHeight();
  const auto p = AureliusHud::palette();
  const int f10 = AureliusHud::font10();
  const int f12 = AureliusHud::font12();
  const int lh10 = std::max(1, renderer.getLineHeight(f10));
  const int lh12 = std::max(1, renderer.getLineHeight(f12));
  const auto lay = EndOfBookStamp::computeLayout(w, h, !bookAuthor.empty());
  const bool hasNext = !names.empty();
  const auto activeTarget = EndOfBookStamp::targetForIndex(selector.load(std::memory_order_relaxed), hasNext);

  auto drawCentered = [&](int font, int y, const char* text, bool inkColor) {
    if (!text || !text[0]) return;
    char fit[96];
    AureliusHud::fitText(renderer, font, text, fit, sizeof(fit), std::max(8, w - 32));
    const int tw = renderer.getTextWidth(font, fit);
    renderer.drawText(font, std::max(16, (w - tw) / 2), y, fit, inkColor);
  };

  AureliusHud::fillPaper(renderer);
  AureliusHud::drawHeader(renderer, AureliusHud::Screen::Finished);
  AureliusHud::drawMark(renderer, lay.markCx, lay.markCy, lay.markSize, p.ink);

  drawCentered(f12, lay.kickerY, "// BOOK COMPLETE", p.ink);
  renderer.drawLine(w / 2 - lay.ruleHalfW, lay.ruleY, w / 2 + lay.ruleHalfW, lay.ruleY, p.ink);
  drawCentered(f10, lay.titleY, bookTitle.c_str(), p.ink);
  if (!bookAuthor.empty()) {
    drawCentered(f10, lay.authorY, bookAuthor.c_str(), p.ink);
  }

  char stats[64];
  EndOfBookStamp::formatStats(stats, sizeof(stats), streakDays, finishedBooks);
  drawCentered(f10, lay.statsY, stats, p.ink);

  const auto& c = lay.nextCard;
  if (hasNext) {
    const bool cardSel = (activeTarget == EndOfBookStamp::Target::NextBook);
    if (cardSel) {
      renderer.fillRect(c.x, c.y, c.w, c.h, p.ink);
    } else {
      renderer.fillRect(c.x, c.y, c.w, c.h, p.paper);
      renderer.drawRect(c.x, c.y, c.w, c.h, 1, p.ink);
    }
    const bool fg = cardSel ? p.paper : p.ink;
    char head[48];
    AureliusHud::fitText(renderer, f10, "NEXT  //  UP FROM THIS SHELF", head, sizeof(head), std::max(8, c.w - 48));
    renderer.drawText(f10, c.x + 16, c.y + (lay.compact ? 10 : 12), head, fg);
    char book[96];
    AureliusHud::fitText(renderer, f10, nextBookLabel.c_str(), book, sizeof(book), std::max(8, c.w - 56));
    renderer.drawText(f10, c.x + 16, c.y + (lay.compact ? 38 : 42), book, fg);
    renderer.drawText(f12, c.x + c.w - 28, c.y + std::max(0, (c.h - lh12) / 2), ">", fg);
  } else {
    drawCentered(f10, c.y + std::max(0, (c.h - lh10) / 2), "NO MORE BOOKS ON THIS SHELF", p.ink);
  }

  drawCentered(f10, lay.hintY, "OK: OPEN  //  BACK: LAST PAGE", p.ink);

  renderer.fillRect(lay.bar.x, lay.bar.y, lay.bar.w, lay.bar.h, p.paper);
  renderer.drawLine(0, lay.bar.y, w - 1, lay.bar.y, p.ink);
  static const char* const kLabels[3] = {"LIBRARY", "GOALS", "MORE BOOKS"};
  static constexpr EndOfBookStamp::Target kTargets[3] = {EndOfBookStamp::Target::Library, EndOfBookStamp::Target::Goals,
                                                         EndOfBookStamp::Target::MoreBooks};
  for (int s = 1; s < 3; ++s) {
    const int sx = lay.barSlot(s).x;
    renderer.drawLine(sx, lay.bar.y + 1, sx, lay.bar.y + lay.bar.h - 1, p.ink);
  }
  for (int s = 0; s < 3; ++s) {
    const auto slot = lay.barSlot(s);
    const bool slotSel = (activeTarget == kTargets[s]);
    if (slotSel) {
      const int x0 = slot.x + (s > 0 ? 1 : 0);
      renderer.fillRect(x0, slot.y + 1, slot.w - (s > 0 ? 1 : 0), slot.h - 1, p.ink);
    }
    const bool fg = slotSel ? p.paper : p.ink;
    char lab[24];
    AureliusHud::fitText(renderer, f10, kLabels[s], lab, sizeof(lab), std::max(8, slot.w - 8));
    const int lw = renderer.getTextWidth(f10, lab);
    renderer.drawText(f10, slot.x + std::max(4, (slot.w - lw) / 2), slot.y + std::max(0, (slot.h - lh10) / 2), lab, fg);
  }
}

void EndOfBookOptions::render(GfxRenderer& renderer, const MappedInputManager& input) {
  renderedOnce = true;
  if (AureliusHud::active()) {
    renderStamp(renderer);
    return;
  }
  const auto& metrics = UITheme::getInstance().getMetrics();

  if (!menuActive()) {
    // No suggestions: the historical plain end screen. 3/8 of the screen height matches
    // the previous fixed position on the 480x800 panel and scales to other resolutions.
    renderer.drawCenteredText(UI_12_FONT_ID, renderer.getScreenHeight() * 3 / 8, tr(STR_END_OF_BOOK), true,
                              EpdFontFamily::BOLD);
    return;
  }

  // Suggestion menu: title, list (+ Home entry) and button hints. The hints are drawn at
  // the physical front buttons, which is a logical side/top edge in the rotated
  // orientations — lay out inside the safe area so nothing hides behind them. Vertical
  // positions derive from the safe-area height and font line heights so other panel
  // resolutions scale (review request on #2532).
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int titleY = safe.y + safe.height / 8;
  const int subtitleY = titleY + renderer.getLineHeight(UI_12_FONT_ID) + metrics.verticalSpacing;

  UITheme::drawCenteredText(renderer, safe, UI_12_FONT_ID, titleY, tr(STR_END_OF_BOOK), true, EpdFontFamily::BOLD);
  UITheme::drawCenteredText(renderer, safe, UI_10_FONT_ID, subtitleY, tr(STR_EOB_CONTINUE_WITH));

  // The list renders through the FreeInkApp so its rows register touch hit
  // rects; renderUi re-derives the device context, picking up any rotation
  // since construction (reader menu rotate).
  renderUi();

  const auto labels = input.mapLabels(tr(STR_BACK), tr(STR_OPEN), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}
