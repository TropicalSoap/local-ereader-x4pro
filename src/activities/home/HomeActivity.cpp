#include "HomeActivity.h"

#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <Memory.h>
#include <Xtc.h>

#include <algorithm>
#include <cstring>
#include <vector>

#include "AureliusPerf.h"
#include "AureliusShelf.h"
#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "OpdsServerStore.h"
#include "ReadingLog.h"
#include "RecentBooksStore.h"
#include "components/AureliusHud.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/BootGuard.h"
#include "util/TaskWatchdog.h"

HomeActivity::Place HomeActivity::lastPlace_;

int HomeActivity::getMenuItemCount() const {
  // Cover grid tabs are File Browser, Library, File transfer, Settings.
  int count = 4;
  if (!recentBooks.empty()) {
    count += recentBooks.size();
  }
  if (hasOpdsServers) {
    count++;
  }
  return count;
}

void HomeActivity::loadRecentBooks(int maxBooks) {
  recentBooks.clear();
  const auto& books = RECENT_BOOKS.getBooks();
  recentBooks.reserve(coverGridUi ? maxBooks : std::min(static_cast<int>(books.size()), maxBooks));

  for (const RecentBook& book : books) {
    // Limit to maximum number of recent books
    if (recentBooks.size() >= maxBooks) {
      break;
    }

    // Skip if file no longer exists
    if (RecentBooksStore::isMissing(book)) {
      continue;
    }

    recentBooks.push_back(book);
  }
}

void HomeActivity::fillCoverGridFromLibrary(const int cap) {
  if (static_cast<int>(recentBooks.size()) >= cap) return;
  // Keep the index and record together off the task stack; reuse for every row.
  struct LibraryReader {
    library::LibraryIndexFile index;
    library::ClixRecord record;
  };
  auto reader = makeUniqueNoThrow<LibraryReader>();
  if (!reader) {
    LOG_ERR("HOME", "OOM: library index");
    return;
  }
  auto& index = reader->index;
  auto& record = reader->record;
  // Shelving renames the file after this index was built. A stale index still
  // names the root path, and the shelf then skips the book as missing.
  if (library::isLibraryIndexDirty() || !index.open(library::libraryIndexPath())) {
    index.close();
    GUI.drawPopup(renderer, tr(STR_LIBRARY_REBUILDING));
    library::BuildStats stats;
    if (!library::buildLibraryIndex("/", stats, SETTINGS.libraryUseMetadata != 0) ||
        !index.open(library::libraryIndexPath())) {
      LOG_ERR("HOME", "Cannot populate cover grid from library");
      return;
    }
  }
  for (uint16_t row = 0; row < index.bookCount() && static_cast<int>(recentBooks.size()) < cap; ++row) {
    RecentBook book;
    if (!index.readRecord(index.ordinalForRow(library::SortOrder::RecentDesc, row), record) ||
        !index.readPath(record, book.path))
      continue;
    if (std::any_of(recentBooks.begin(), recentBooks.end(),
                    [&](const RecentBook& existing) { return existing.path == book.path; }) ||
        RecentBooksStore::isMissing(book))
      continue;
    if (!index.readTitle(record, book.title) && !index.readName(record, book.title)) continue;
    index.readAuthor(record, book.author);
    if (index.ioFailed()) break;
    recentBooks.push_back(std::move(book));
    if ((row & 7) == 0) resetTaskWatchdogIfSubscribed();
  }
}

void HomeActivity::loadNowReading() {
  nowReading_ = AureliusShelf::NowReading{};
  for (const RecentBook& book : RECENT_BOOKS.getBooks()) {
    if (RecentBooksStore::isMissing(book)) continue;
    nowReading_.present = true;
    nowReading_.path = book.path;
    nowReading_.title = book.title.empty() ? tr(STR_LIBRARY_UNKNOWN_TITLE) : book.title;
    nowReading_.author = book.author;
    nowReading_.percent = AureliusShelf::shelfBookState(book).percent;
    break;
  }
  if (!nowReading_.present) return;
  resetTaskWatchdogIfSubscribed();
  // The percent stays the reader's (the end of the page on screen), as on the cover tick.
  loadBookPosition(nowReading_.path, nowReading_.position);
  uint32_t today = 0;
  if (nowReading_.position.hasPagesLeft && READING_LOG.currentYmd(today)) {
    nowReading_.daysLeft = ReadingCalendar::daysToFinish(nowReading_.position.pagesLeft, READING_LOG.recentPace(today));
  }
}

void HomeActivity::loadSelectedReading() {
  nowReading_ = AureliusShelf::NowReading{};
  if (recentBooks.empty()) return;
  int index = selectorIndex;
  if (index < 0) index = 0;
  if (index >= static_cast<int>(recentBooks.size())) index = static_cast<int>(recentBooks.size()) - 1;
  const RecentBook& book = recentBooks[index];
  nowReading_.present = true;
  nowReading_.path = book.path;
  nowReading_.title = book.title.empty() ? tr(STR_LIBRARY_UNKNOWN_TITLE) : book.title;
  nowReading_.author = book.author;
  nowReading_.percent = AureliusShelf::shelfBookState(book).percent;
  resetTaskWatchdogIfSubscribed();
  loadBookPosition(nowReading_.path, nowReading_.position);
  uint32_t today = 0;
  if (nowReading_.position.hasPagesLeft && READING_LOG.currentYmd(today)) {
    nowReading_.daysLeft = ReadingCalendar::daysToFinish(nowReading_.position.pagesLeft, READING_LOG.recentPace(today));
  }
}

int HomeActivity::shelfCoverHeight() const {
  return AureliusShelf::coverHeight(renderer.getScreenWidth(), renderer.getScreenHeight());
}

int HomeActivity::thumbHeightForIndex(const int index) const {
  if (!AureliusShelf::homeIsCarousel()) return shelfCoverHeight();
  return index == selectorIndex ? AureliusShelf::heroThumbHeight() : AureliusShelf::sideThumbHeight();
}

bool HomeActivity::shelfThumbReady(const RecentBook& book, const int height) const {
  if (book.coverBmpPath.empty()) return false;
  return Storage.exists(UITheme::getCoverThumbPath(book.coverBmpPath, height).c_str());
}

bool HomeActivity::buildShelfThumb(RecentBook& book, const int height) {
  resetTaskWatchdogIfSubscribed();
  if (book.coverBmpPath.empty()) {
    if (FsHelpers::hasEpubExtension(book.path)) {
      auto epub = makeUniqueNoThrow<Epub>(book.path, "/.crosspoint");
      if (!epub) return false;
      book.coverBmpPath = epub->getThumbBmpPath();
    } else if (FsHelpers::hasXtcExtension(book.path)) {
      auto xtc = makeUniqueNoThrow<Xtc>(book.path, "/.crosspoint");
      if (!xtc) return false;
      book.coverBmpPath = xtc->getThumbBmpPath();
    } else {
      return false;
    }
  }
  if (shelfThumbReady(book, height)) return true;
  const std::string thumb = UITheme::getCoverThumbPath(book.coverBmpPath, height);
  bool ok = false;
  if (FsHelpers::hasEpubExtension(book.path)) {
    auto epub = makeUniqueNoThrow<Epub>(book.path, "/.crosspoint");
    if (epub) {
      resetTaskWatchdogIfSubscribed();
      ok = epub->generateThumbBmpFromSource(height);
      if (ok) book.coverBmpPath = epub->getThumbBmpPath();
    }
  } else if (FsHelpers::hasXtcExtension(book.path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(book.path, "/.crosspoint");
    if (xtc && xtc->load()) {
      resetTaskWatchdogIfSubscribed();
      ok = xtc->generateThumbBmp(height);
      if (ok) book.coverBmpPath = xtc->getThumbBmpPath();
    }
  }
  resetTaskWatchdogIfSubscribed();
  if (!ok && !book.coverBmpPath.empty() && !Storage.exists(thumb.c_str())) {
    HalFile empty;
    Storage.openFileForWrite("SHELF", thumb, empty);
  }
  return ok;
}

void HomeActivity::resolveGridCoverPaths() {
  for (auto& book : recentBooks) {
    if (!book.coverBmpPath.empty()) continue;
    // Constructors only derive cache paths; no metadata parsing or image generation.
    // Keep these large objects off the task stack and release each before the next book.
    if (FsHelpers::hasEpubExtension(book.path)) {
      auto epub = makeUniqueNoThrow<Epub>(book.path, "/.crosspoint");
      if (!epub) {
        LOG_ERR("HOME", "OOM: EPUB thumbnail path");
        continue;
      }
      book.coverBmpPath = epub->getThumbBmpPath();
    } else if (FsHelpers::hasXtcExtension(book.path)) {
      auto xtc = makeUniqueNoThrow<Xtc>(book.path, "/.crosspoint");
      if (!xtc) {
        LOG_ERR("HOME", "OOM: XTC thumbnail path");
        continue;
      }
      book.coverBmpPath = xtc->getThumbBmpPath();
    }
  }
}

void HomeActivity::loadGridCover(RecentBook& book, int height, bool& showingLoading, Rect& popupRect) {
  if (!book.coverBmpPath.empty() && Storage.exists(UITheme::getCoverThumbPath(book.coverBmpPath, height).c_str()))
    return;
  // Only one parser lives at a time; EPUB/XTC objects exceed the stack budget.
  if (FsHelpers::hasEpubExtension(book.path)) {
    auto epub = makeUniqueNoThrow<Epub>(book.path, "/.crosspoint");
    if (!epub) {
      LOG_ERR("HOME", "OOM: cover EPUB");
      return;
    }
    book.coverBmpPath = epub->getThumbBmpPath();
    if (Storage.exists(epub->getThumbBmpPath(height).c_str())) return;
    if (!showingLoading) {
      showingLoading = true;
      popupRect = GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
      GUI.fillPopupProgress(renderer, popupRect, 0);
    }
    if (epub->generateThumbBmpFromSource(height)) {
      return;
    }
  } else if (FsHelpers::hasXtcExtension(book.path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(book.path, "/.crosspoint");
    if (!xtc) {
      LOG_ERR("HOME", "OOM: cover XTC");
      return;
    }
    book.coverBmpPath = xtc->getThumbBmpPath();
    if (Storage.exists(xtc->getThumbBmpPath(height).c_str())) return;
    if (!showingLoading) {
      showingLoading = true;
      popupRect = GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
      GUI.fillPopupProgress(renderer, popupRect, 0);
    }
    if (xtc->load() && xtc->generateThumbBmp(height)) {
      return;
    }
  }
  book.coverBmpPath.clear();
}

void HomeActivity::loadRecentCovers() {
  recentsLoading = true;
  bool showingLoading = false;
  Rect popupRect;

  int progress = 0;
  for (RecentBook& book : recentBooks) {
    // The cover grid draws each slot at its own size; generating at any other
    // height would rescale the dithered thumb at draw time and alias badly.
    loadGridCover(book, coverGridUi->thumbHeightFor(progress), showingLoading, popupRect);
    ++progress;
    if (showingLoading) GUI.fillPopupProgress(renderer, popupRect, progress * 100 / recentBooks.size());
  }

  recentsLoaded = true;
  recentsLoading = false;
}

void HomeActivity::onEnter() {
  Activity::onEnter();

  hasOpdsServers = OPDS_STORE.hasServers();
  hasCrashReport_ = Storage.exists("/crash_report.txt");

  const auto& metrics = UITheme::getInstance().getMetrics();
  if (UITheme::getInstance().hasCoverGridHome()) {
    // Screen-lifetime interaction tables and component properties exceed the stack budget.
    coverGridUi = makeUniqueNoThrow<CoverGridHomeUi>(renderer);
    if (!coverGridUi) LOG_ERR("HOME", "OOM: cover grid UI; using standard home");
  }
  loadRecentBooks(coverGridUi ? CoverGridHomeUi::MAX_BOOKS : metrics.homeRecentBooksCount);
  hasContinueReading = !recentBooks.empty();
  if (coverGridUi) {
    fillCoverGridFromLibrary(CoverGridHomeUi::MAX_BOOKS);
    resolveGridCoverPaths();
    coverGridUi->begin(recentBooks, hasOpdsServers, hasContinueReading);
  } else {
    fillCoverGridFromLibrary(48);
    // Covers already on the card show in the first frame, not one repaint per book.
    resolveGridCoverPaths();
    if (!AureliusShelf::homeIsCarousel()) loadNowReading();
  }

  const bool returning = initialMenuItem != HomeMenuItem::NONE;
  if (coverGridUi) {
    selectorIndex =
        returning ? static_cast<int>(recentBooks.size()) + menuItemToIndex(initialMenuItem, hasOpdsServers) : 0;
  } else if (returning || lastPlace_.surface != HomeSurface::Shelf) {
    surface_ = lastPlace_.surface;
    selectorIndex = lastPlace_.selector;
    doorIndex_ = lastPlace_.doorIndex;
    gridOriginRow_ = lastPlace_.gridOriginRow;
    historyIndex_ = lastPlace_.historyIndex;
    shelfFocus_ = lastPlace_.focus;
  }
  showBootGuardSkip = BootGuard::consumeSkippedMessage();
  if (!coverGridUi && AureliusShelf::homeIsCarousel()) loadSelectedReading();

  // Trigger first update
  requestUpdate();
}

void HomeActivity::onExit() {
  Activity::onExit();
  lastPlace_ = Place{surface_, selectorIndex, doorIndex_, gridOriginRow_, historyIndex_, shelfFocus_};

  coverGridUi.reset();
  AureliusShelf::clearCoverCache();
}

void HomeActivity::loop() {
  const int menuCount = getMenuItemCount();

  auto activateSelection = [this] {
    if (selectorIndex < recentBooks.size()) {
      onSelectBook(recentBooks[selectorIndex].path);
      return;
    }
    const int menuIndex = selectorIndex - static_cast<int>(recentBooks.size());
    switch (indexToMenuItem(menuIndex, hasOpdsServers)) {
      case HomeMenuItem::FILE_BROWSER:
        onFileBrowserOpen();
        break;
      case HomeMenuItem::RECENTS:
        onRecentsOpen();
        break;
      case HomeMenuItem::LIBRARY:
        onLibraryOpen();
        break;
      case HomeMenuItem::HABITS:
        onHabitsOpen();
        break;
      case HomeMenuItem::OPDS_BROWSER:
        onOpdsBrowserOpen();
        break;
      case HomeMenuItem::FILE_TRANSFER:
        onFileTransferOpen();
        break;
      case HomeMenuItem::SETTINGS_MENU:
        onSettingsOpen();
        break;
      default:
        break;
    }
  };

  if (!coverGridUi) {
    if (!libraryReloaded_ && library::isLibraryIndexDirty()) {
      libraryReloaded_ = true;
      {
        RenderLock lock(*this);
        const auto& metrics = UITheme::getInstance().getMetrics();
        recentBooks.clear();
        loadRecentBooks(metrics.homeRecentBooksCount);
        fillCoverGridFromLibrary(48);
        resolveGridCoverPaths();
        selectorIndex = 0;
        gridOriginRow_ = 0;
        gridPartial_ = false;
        focusPartial_ = false;
        thumbsSettled_ = false;
        if (AureliusShelf::homeIsCarousel())
          loadSelectedReading();
        else
          loadNowReading();
      }
      requestUpdate();
      return;
    }
    const int bookCount = static_cast<int>(recentBooks.size());
    if (bookCount == 0)
      selectorIndex = 0;
    else if (selectorIndex >= bookCount)
      selectorIndex = bookCount - 1;
    if (firstRenderDone && surface_ == HomeSurface::Shelf && bookCount > 0 && !thumbsSettled_) {
      auto buildAt = [this](const int slot, const int height) {
        const RecentBook& book = recentBooks[slot];
        // Only EPUB and XTC have covers; anything else would be retried, and repainted, on every pass.
        if (!FsHelpers::hasEpubExtension(book.path) && !FsHelpers::hasXtcExtension(book.path)) return false;
        if (shelfThumbReady(book, height)) return false;
        buildShelfThumb(recentBooks[slot], height);
        requestUpdate();
        return true;
      };
      bool built = false;
      if (AureliusShelf::homeIsCarousel()) {
        int slots[3];
        int n = 0;
        auto add = [&](const int i) {
          if (i < 0 || i >= bookCount) return;
          for (int k = 0; k < n; ++k) {
            if (slots[k] == i) return;
          }
          slots[n++] = i;
        };
        add(selectorIndex);
        if (bookCount >= 3) {
          add((selectorIndex + bookCount - 1) % bookCount);
          add((selectorIndex + 1) % bookCount);
        } else if (bookCount == 2) {
          add(1 - selectorIndex);
        }
        for (int i = 0; i < n && !built; ++i) built = buildAt(slots[i], thumbHeightForIndex(slots[i]));
        // The selected book will become a peek on the next step; keep a side thumb ready.
        if (!built && bookCount > 1) built = buildAt(selectorIndex, AureliusShelf::sideThumbHeight());
      } else {
        const auto grid = AureliusShelf::gridLayout(renderer.getScreenWidth(), renderer.getScreenHeight());
        AureliusShelf::clampGridOrigin(gridOriginRow_, selectorIndex, bookCount, grid.cols, grid.fullRows);
        const int window = grid.fullRows * grid.cols;
        const int begin = gridOriginRow_ * grid.cols;
        const int end = std::min(bookCount, begin + window);
        for (int slot = begin; slot < end; ++slot) {
          if (buildAt(slot, thumbHeightForIndex(slot))) {
            built = true;
            break;
          }
        }
        for (int slot = 0; slot < bookCount && !built; ++slot) built = buildAt(slot, thumbHeightForIndex(slot));
      }
      thumbsSettled_ = !built;
    }
    if (surface_ == HomeSurface::Files) {
      const int rows = fileDoorRows();
      if (doorIndex_ >= rows) doorIndex_ = rows - 1;
      buttonNavigator.onNext([this, rows] {
        doorIndex_ = ButtonNavigator::nextIndex(doorIndex_, rows);
        requestUpdate();
      });
      buttonNavigator.onPrevious([this, rows] {
        doorIndex_ = ButtonNavigator::previousIndex(doorIndex_, rows);
        requestUpdate();
      });
      if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
        surface_ = HomeSurface::Device;
        doorIndex_ = 0;
        requestUpdate();
        return;
      }
      int tapped = -1;
      for (int i = 0; i < rows; ++i) {
        const int top = AureliusHud::active() ? AureliusHud::listTop() : AureliusShelf::kDoorTop;
        const int rowH = AureliusHud::active() ? AureliusHud::listRowHeight() : AureliusShelf::kDoorRowH;
        if (mappedInput.wasTapInRect(0, top + i * rowH, renderer.getScreenWidth(), rowH)) tapped = i;
      }
      if (tapped >= 0) doorIndex_ = tapped;
      if (tapped >= 0 || mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
        switch (doorIndex_) {
          case 0:
            activityManager.goToRecentBooks();
            break;
          case 1:
            activityManager.goToFileBrowser("/");
            break;
          case 2:
            activityManager.goToFileBrowser("/screenshots");
            break;
          case 3:
            activityManager.goToReader("/crash_report.txt");
            break;
          default:
            break;
        }
      }
      return;
    }
    if (surface_ == HomeSurface::History) {
      const int rows = AureliusShelf::historyCount();
      buttonNavigator.onNext([this, rows] {
        historyIndex_ = ButtonNavigator::nextIndex(historyIndex_, rows);
        requestUpdate();
      });
      buttonNavigator.onPrevious([this, rows] {
        historyIndex_ = ButtonNavigator::previousIndex(historyIndex_, rows);
        requestUpdate();
      });
      if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
        surface_ = HomeSurface::Shelf;
        requestUpdate();
        return;
      }
      int tapped = -1;
      const int top = AureliusHud::active() ? AureliusHud::listTop() : AureliusShelf::kHistoryTop;
      const int rowH = AureliusHud::active() ? AureliusHud::listRowHeight() : AureliusShelf::kHistoryRowH;
      const int window = std::max(1, (renderer.getScreenHeight() - top) / rowH);
      int first = historyIndex_ - 1;
      if (first < 0) first = 0;
      if (first + window > rows) first = rows - window;
      if (first < 0) first = 0;
      for (int row = first; row < rows && row < first + window; ++row) {
        const int y = top + (row - first) * rowH;
        if (mappedInput.wasTapInRect(0, y, renderer.getScreenWidth(), rowH)) tapped = row;
      }
      if (tapped >= 0) historyIndex_ = tapped;
      if ((tapped == 0 || (historyIndex_ == 0 && mappedInput.wasReleased(MappedInputManager::Button::Confirm)))) {
        surface_ = HomeSurface::Device;
        doorIndex_ = 0;
        requestUpdate();
        return;
      }
      if (tapped > 0) requestUpdate();
      return;
    }
    if (surface_ == HomeSurface::Device) {
      const auto bumpDevice = [this](int dx, int dy) {
        const int from = doorIndex_;
        if (AureliusHud::active()) {
          AureliusHud::moveDeviceTile(doorIndex_, dx, dy);
        } else if (dy != 0) {
          doorIndex_ = (dy > 0) ? ButtonNavigator::nextIndex(from, AureliusShelf::kDeviceRows)
                                : ButtonNavigator::previousIndex(from, AureliusShelf::kDeviceRows);
        }
        if (doorIndex_ != from) {
          devicePartial_ = AureliusHud::active();
          requestUpdate();
        }
      };
      if (AureliusHud::active()) {
        // Bind Up/Down/Left/Right only. onNext/onPrevious are NavNext/NavPrevious,
        // which share the side buttons with Left/Right on this board and would
        // move twice (down and right) on a single press.
        buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Down}, [bumpDevice] { bumpDevice(0, 1); });
        buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Up}, [bumpDevice] { bumpDevice(0, -1); });
        buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Left}, [bumpDevice] { bumpDevice(-1, 0); });
        buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Right}, [bumpDevice] { bumpDevice(1, 0); });
      } else {
        buttonNavigator.onNext([bumpDevice] { bumpDevice(0, 1); });
        buttonNavigator.onPrevious([bumpDevice] { bumpDevice(0, -1); });
      }
      if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
        surface_ = HomeSurface::History;
        historyIndex_ = 0;
        requestUpdate();
        return;
      }
      int tapped = -1;
      if (AureliusHud::active()) {
        for (int i = 0; i < AureliusHud::deviceSelectable(); ++i) {
          int x, y, w, h;
          AureliusHud::deviceTileRect(renderer, i, x, y, w, h);
          if (mappedInput.wasTapInRect(x, y, w, h)) tapped = i;
        }
      } else {
        for (int i = 0; i < AureliusShelf::kDeviceRows; ++i) {
          if (mappedInput.wasTapInRect(0, AureliusShelf::kDoorTop + i * AureliusShelf::kDoorRowH,
                                       renderer.getScreenWidth(), AureliusShelf::kDoorRowH))
            tapped = i;
        }
      }
      if (tapped >= 0) doorIndex_ = tapped;
      if (tapped >= 0 || mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
        switch (doorIndex_) {
          case 0:
            surface_ = HomeSurface::Files;
            doorIndex_ = 0;
            requestUpdate();
            break;
          case 1:
            onHabitsOpen();
            break;
          case 2:
            if (hasOpdsServers)
              onOpdsBrowserOpen();
            else
              onLibraryOpen();
            break;
          case 3:
            onFileTransferOpen();
            break;
          default:
            onSettingsOpen();
            break;
        }
      }
      return;
    }

    if (AureliusShelf::homeIsCarousel() && carouselBurst_ >= 2 && !ghostClean_) {
      int hx = 0;
      int hy = 0;
      const bool held = mappedInput.isPressed(MappedInputManager::Button::Left) ||
                        mappedInput.isPressed(MappedInputManager::Button::Right) ||
                        mappedInput.isScreenTouchHeld(hx, hy);
      if (!held && millis() - lastCarouselMoveMs_ >= 400) {
        ghostClean_ = true;
        carouselBurst_ = 0;
        requestUpdate();
      }
    }

    if (AureliusShelf::homeIsCarousel()) {
      using Focus = AureliusShelf::ShelfFocus;
      const auto setFocus = [this](const Focus focus) {
        focusPartial_ = !gridPartial_;
        gridPartial_ = false;
        shelfFocus_ = focus;
        requestUpdate();
      };
      if (shelfFocus_ == Focus::Panel) shelfFocus_ = Focus::Cover;
      auto moveSelection = [this, bookCount](const int next, const int steps) {
        if (bookCount <= 0) return;
        const int wrapped = (next % bookCount + bookCount) % bookCount;
        if (wrapped == selectorIndex) return;
        {
          RenderLock lock(*this);
          selectorIndex = wrapped;
          ensureCarouselThumbs(wrapped);
          thumbsSettled_ = true;
          loadSelectedReading();
          gridPartial_ = true;
          noteCarouselMove(steps < 1 ? 1 : steps);
        }
        requestUpdate();
      };
      if (shelfFocus_ != Focus::Cover) {
        const bool onBar = AureliusShelf::shelfFocusOnBar(shelfFocus_);
        const bool up = mappedInput.wasReleased(MappedInputManager::Button::Up);
        const bool down = mappedInput.wasReleased(MappedInputManager::Button::Down);
        if (mappedInput.wasReleased(MappedInputManager::Button::Back) || (shelfFocus_ == Focus::Header && down)) {
          setFocus(Focus::Cover);
          return;
        }
        if (onBar && up) {
          setFocus(Focus::Cover);
          return;
        }
        if (onBar && mappedInput.wasReleased(MappedInputManager::Button::Left)) {
          setFocus(AureliusShelf::prevBarFocus(shelfFocus_));
          return;
        }
        if (onBar && mappedInput.wasReleased(MappedInputManager::Button::Right)) {
          setFocus(AureliusShelf::nextBarFocus(shelfFocus_));
          return;
        }
        if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
          if (shelfFocus_ == Focus::Header) {
            surface_ = HomeSurface::History;
            historyIndex_ = 0;
            requestUpdate();
          } else {
            openBarFocus(shelfFocus_);
          }
          return;
        }
      } else {
        buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Left},
                                             [&moveSelection, this] { moveSelection(selectorIndex - 1, 1); });
        buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Right},
                                             [&moveSelection, this] { moveSelection(selectorIndex + 1, 1); });
        if (mappedInput.wasReleased(MappedInputManager::Button::Up)) setFocus(Focus::Header);
        if (mappedInput.wasReleased(MappedInputManager::Button::Down)) setFocus(Focus::Files);
        if (bookCount > 0 && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
          onSelectBook(recentBooks[selectorIndex].path);
          return;
        }
      }
      if (gridPartial_) return;
      const int pageW = renderer.getScreenWidth();
      const int pageH = renderer.getScreenHeight();
      const int barY = std::max(AureliusShelf::kHeaderH, pageH - AureliusShelf::kActionRowH);
      const int stageTop = AureliusHud::active() ? AureliusHud::chromeTop(true) : AureliusShelf::kHeaderH;
      if (!mappedInput.wasBackGesture()) {
        int sx = 0, sy = 0, ex = 0, ey = 0;
        if (mappedInput.decodeSwipe(sx, sy, ex, ey) && sy >= stageTop && sy < barY) {
          const auto dir = mappedInput.wasSwipe();
          if (dir == MappedInputManager::SwipeDir::Left || dir == MappedInputManager::SwipeDir::Right) {
            const int adx = ex > sx ? ex - sx : sx - ex;
            int steps = 1;
            if (adx >= 240) steps = 2;
            if (adx >= 400) steps = 3;
            if (shelfFocus_ != Focus::Cover) setFocus(Focus::Cover);
            if (dir == MappedInputManager::SwipeDir::Left)
              moveSelection(selectorIndex + steps, steps);
            else
              moveSelection(selectorIndex - steps, steps);
            return;
          }
        }
      }
      int tx = 0, ty = 0;
      if (mappedInput.wasScreenTapped(tx, ty)) {
        if (ty < AureliusShelf::kHeaderH && tx < pageW / 2) {
          surface_ = HomeSurface::History;
          historyIndex_ = 0;
          requestUpdate();
          return;
        }
        if (ty >= barY) {
          openBarFocus(AureliusShelf::barFocusAtX(tx, pageW));
          return;
        }
        const int detailsH = AureliusShelf::reservedCarouselDetails(renderer);
        const auto layout = AureliusShelf::carouselLayout(pageW, pageH, detailsH, bookCount, selectorIndex);
        if (bookCount > 0 && ((tx >= layout.heroX && tx < layout.heroX + layout.heroW && ty >= layout.heroY &&
                               ty < layout.heroY + layout.heroH) ||
                              (ty >= layout.detailsY && ty < layout.barY))) {
          onSelectBook(recentBooks[selectorIndex].path);
          return;
        }
        if (layout.hasLeft) {
          const int visX = std::max(0, layout.leftX);
          const int visW = layout.sideW + std::min(0, layout.leftX);
          if (visW > 0 && tx >= visX && tx < visX + visW && ty >= layout.sideY && ty < layout.sideY + layout.sideH) {
            moveSelection(selectorIndex - 1, 1);
            return;
          }
        }
        if (layout.hasRight && tx >= layout.rightX && tx < layout.rightX + layout.sideW && ty >= layout.sideY &&
            ty < layout.sideY + layout.sideH) {
          moveSelection(selectorIndex + 1, 1);
          return;
        }
      }
      return;
    }

    const auto grid = AureliusShelf::gridLayout(renderer.getScreenWidth(), renderer.getScreenHeight());
    AureliusShelf::clampGridOrigin(gridOriginRow_, selectorIndex, bookCount, grid.cols, grid.fullRows);
    using Focus = AureliusShelf::ShelfFocus;
    // A move that is not painted yet takes the next frame whole, so it is not lost.
    const auto setFocus = [this](const Focus focus) {
      focusPartial_ = !gridPartial_;
      gridPartial_ = false;
      shelfFocus_ = focus;
      requestUpdate();
    };
    // The panel takes the selection only while there is a book to open.
    if (shelfFocus_ == Focus::Panel && !nowReading_.present) shelfFocus_ = Focus::Cover;
    if (shelfFocus_ != Focus::Cover) {
      const bool onBar = AureliusShelf::shelfFocusOnBar(shelfFocus_);
      const bool up = mappedInput.wasReleased(MappedInputManager::Button::Up);
      const bool down = mappedInput.wasReleased(MappedInputManager::Button::Down);
      if (mappedInput.wasReleased(MappedInputManager::Button::Back) || (shelfFocus_ == Focus::Header && down) ||
          (shelfFocus_ == Focus::Panel && up)) {
        setFocus(Focus::Cover);
        return;
      }
      if (shelfFocus_ == Focus::Panel && down) {
        setFocus(Focus::Files);
        return;
      }
      if (onBar && up) {
        setFocus(nowReading_.present ? Focus::Panel : Focus::Cover);
        return;
      }
      if (onBar && mappedInput.wasReleased(MappedInputManager::Button::Left)) {
        setFocus(AureliusShelf::prevBarFocus(shelfFocus_));
        return;
      }
      if (onBar && mappedInput.wasReleased(MappedInputManager::Button::Right)) {
        setFocus(AureliusShelf::nextBarFocus(shelfFocus_));
        return;
      }
      if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
        if (shelfFocus_ == Focus::Header) {
          surface_ = HomeSurface::History;
          historyIndex_ = 0;
          requestUpdate();
        } else if (shelfFocus_ == Focus::Panel) {
          onSelectBook(nowReading_.path);
        } else {
          openBarFocus(shelfFocus_);
        }
        return;
      }
    } else {
      auto moveSelection = [this, bookCount, &grid](const int next) {
        if (bookCount <= 0) return;
        int clamped = next;
        if (clamped < 0) clamped = 0;
        if (clamped >= bookCount) clamped = bookCount - 1;
        if (clamped == selectorIndex) return;
        selectorIndex = clamped;
        AureliusShelf::clampGridOrigin(gridOriginRow_, selectorIndex, bookCount, grid.cols, grid.fullRows);
        gridPartial_ = true;
        requestUpdate();
      };
      const int row = bookCount > 0 ? selectorIndex / grid.cols : 0;
      const int lastRow = bookCount > 0 ? (bookCount - 1) / grid.cols : 0;
      if (mappedInput.wasReleased(MappedInputManager::Button::Left)) moveSelection(selectorIndex - 1);
      if (mappedInput.wasReleased(MappedInputManager::Button::Right)) moveSelection(selectorIndex + 1);
      if (mappedInput.wasReleased(MappedInputManager::Button::Up)) {
        if (row == 0)
          setFocus(Focus::Header);
        else
          moveSelection(selectorIndex - grid.cols);
      }
      if (mappedInput.wasReleased(MappedInputManager::Button::Down)) {
        if (row != lastRow)
          moveSelection(selectorIndex + grid.cols);
        else if (nowReading_.present)
          setFocus(Focus::Panel);
        else
          setFocus(AureliusShelf::barFocusForSlot(((selectorIndex % grid.cols) * AureliusShelf::kBarSlots) /
                                                  (grid.cols > 0 ? grid.cols : 1)));
      }
      if (bookCount > 0 && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
        onSelectBook(recentBooks[selectorIndex].path);
        return;
      }
    }
    // Taps hit the page on screen, which is behind until a pending move is painted.
    if (gridPartial_) return;
    const int pageW = renderer.getScreenWidth();
    if (mappedInput.wasTapInRect(0, 0, pageW / 2, AureliusShelf::kHeaderH)) {
      surface_ = HomeSurface::History;
      historyIndex_ = 0;
      requestUpdate();
      return;
    }
    {
      int tx = 0, ty = 0;
      if (mappedInput.wasScreenTapped(tx, ty) && ty >= grid.barY && ty < grid.barY + grid.barH) {
        openBarFocus(AureliusShelf::barFocusAtX(tx, pageW));
        return;
      }
    }
    if (nowReading_.present && mappedInput.wasTapInRect(grid.panelX, grid.panelY, grid.panelW, grid.panelH)) {
      onSelectBook(nowReading_.path);
      return;
    }
    int tapped = -1;
    for (int row = 0; row < grid.fullRows && tapped < 0; ++row) {
      for (int col = 0; col < grid.cols; ++col) {
        const int x = grid.originX + col * (grid.cellW + grid.gapX);
        const int y = grid.originY + row * (grid.cellH + grid.gapY);
        if (!mappedInput.wasTapInRect(x, y, grid.cellW, grid.cellH)) continue;
        tapped = AureliusShelf::gridCellIndexAt(grid, gridOriginRow_, bookCount, x + 1, y + 1);
        break;
      }
    }
    if (tapped >= 0) onSelectBook(recentBooks[tapped].path);
    return;
  }

  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up) {
    selectorIndex = ButtonNavigator::nextIndex(selectorIndex, menuCount);
    requestUpdate();
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Down) {
    selectorIndex = ButtonNavigator::previousIndex(selectorIndex, menuCount);
    requestUpdate();
    return;
  }

  // Back is otherwise unused on the home menu: open the most recently read
  // book directly (recentBooks is most-recent-first and already pruned of
  // files missing from the SD card).
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) && hasContinueReading && !recentBooks.empty()) {
    onSelectBook(recentBooks[0].path);
    return;
  }

  if (coverGridUi) {
    const int touched = coverGridUi->selectedAction(mappedInput);
    if (touched >= 0 && touched < menuCount) {
      selectorIndex = touched;
      activateSelection();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      activateSelection();
      return;
    }
    // Side page buttons walk the covers, front Left/Right walk the tabs
    // (selectorIndex is flat: books first, then the tab items). A press while
    // selection sits in the other band jumps into this band first.
    const int bookCount = static_cast<int>(recentBooks.size());
    const auto cycleBand = [this](const int base, const int count, const int dir) {
      if (count <= 0) return;
      int idx = selectorIndex - base;
      if (idx < 0 || idx >= count) {
        idx = dir > 0 ? 0 : count - 1;
      } else {
        idx = (idx + count + dir) % count;
      }
      selectorIndex = base + idx;
      requestUpdate();
    };
    buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Up},
                                         [&cycleBand, bookCount] { cycleBand(0, bookCount, -1); });
    buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Down},
                                         [&cycleBand, bookCount] { cycleBand(0, bookCount, +1); });
    buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Left}, [&cycleBand, bookCount, menuCount] {
      cycleBand(bookCount, menuCount - bookCount, -1);
    });
    buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Right}, [&cycleBand, bookCount, menuCount] {
      cycleBand(bookCount, menuCount - bookCount, +1);
    });
    return;
  }
}

void HomeActivity::render(RenderLock&&) {
  renderer.markRenderStart();
  const bool onShelf = firstRenderDone && !coverGridUi && surface_ == HomeSurface::Shelf;
  const bool gridPartial = gridPartial_ && onShelf && drawnSelection_ >= 0;
  const bool focusPartial = focusPartial_ && !gridPartial && onShelf && drawnFocusKnown_ &&
                            gridOriginRow_ == drawnOrigin_ && shelfFocus_ != drawnFocus_;
  const bool ghostClean = ghostClean_ && onShelf && !gridPartial && !focusPartial && !devicePartial_;
  gridPartial_ = false;
  focusPartial_ = false;
  ghostClean_ = false;
  if (ghostClean) {
    AureliusPerf::setScreen("carousel_settle");
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    return;
  }
  if (!gridPartial && !focusPartial && !devicePartial_) {
    if (AureliusHud::active())
      renderer.clearScreen(AureliusHud::clearByte());
    else
      renderer.clearScreen();
  }
  if (surface_ != HomeSurface::Shelf) {
    if (surface_ != HomeSurface::Device || !devicePartial_) {
      drawnSelection_ = -1;
    }
    drawnFocusKnown_ = false;
  }
  if (!coverGridUi) {
    if (surface_ == HomeSurface::Files) {
      AureliusPerf::setScreen("files");
      AureliusShelf::drawFileDoor(renderer, doorIndex_, fileDoorRows());
    } else if (surface_ == HomeSurface::Device) {
      AureliusPerf::setScreen("device");
      if (devicePartial_ && AureliusHud::active() && drawnSelection_ >= 0 && drawnSelection_ != doorIndex_) {
        AureliusHud::paintDeviceTileMove(renderer, drawnSelection_, doorIndex_, hasOpdsServers);
        drawnSelection_ = doorIndex_;
        devicePartial_ = false;
        renderer.displayBuffer(AureliusHud::moveRefresh());
        return;
      }
      devicePartial_ = false;
      AureliusShelf::drawDevice(renderer, doorIndex_, hasOpdsServers);
      drawnSelection_ = doorIndex_;
    } else if (surface_ == HomeSurface::History) {
      AureliusPerf::setScreen("history");
      AureliusShelf::drawHistory(renderer, historyIndex_);
    } else {
      int index = selectorIndex;
      if (recentBooks.empty())
        index = 0;
      else if (index >= static_cast<int>(recentBooks.size()))
        index = static_cast<int>(recentBooks.size()) - 1;
      const int origin = gridOriginRow_;
      const auto focus = shelfFocus_;
      if (gridPartial) {
        AureliusPerf::setScreen("carousel_move");
        if (AureliusShelf::homeIsCarousel()) {
          AureliusShelf::paintCarouselMove(renderer, recentBooks, index, nowReading_);
        } else {
          AureliusShelf::paintGridMove(renderer, recentBooks, drawnSelection_, index, origin, origin != drawnOrigin_);
        }
        drawnSelection_ = index;
        drawnOrigin_ = origin;
        renderer.displayBuffer(HalDisplay::FAST_REFRESH);
        return;
      }
      if (focusPartial) {
        if (AureliusShelf::homeIsCarousel()) {
          AureliusShelf::paintCarouselFocusMove(renderer, recentBooks, index, drawnFocus_, focus, nowReading_);
        } else {
          AureliusShelf::paintFocusMove(renderer, recentBooks, index, origin, drawnFocus_, focus, nowReading_);
        }
        drawnFocus_ = focus;
        drawnSelection_ = focus == AureliusShelf::ShelfFocus::Cover ? index : -1;
        renderer.displayBuffer(HalDisplay::FAST_REFRESH);
        return;
      }
      AureliusPerf::setScreen(AureliusShelf::homeIsCarousel() ? "home_carousel" : "home_grid");
      AureliusShelf::drawLibrary(renderer, recentBooks, index, origin, focus, nowReading_);
      drawnSelection_ = focus == AureliusShelf::ShelfFocus::Cover ? index : -1;
      drawnOrigin_ = origin;
      drawnFocus_ = focus;
      drawnFocusKnown_ = true;
    }
    const auto mode = (cleanInitialRefresh && !firstRenderDone)
                          ? (AureliusHud::active() ? AureliusHud::firstFrameRefresh() : HalDisplay::HALF_REFRESH)
                          : (AureliusHud::active() ? AureliusHud::moveRefresh() : HalDisplay::FAST_REFRESH);
    renderer.displayBuffer(mode);
    if (!firstRenderDone) {
      firstRenderDone = true;
    }
    return;
  }
  if (coverGridUi) {
    coverGridUi->setSelection(selectorIndex);
    UITheme::getInstance().drawCoverGridHome(*coverGridUi);
    // Front Left/Right walk the tabs, so their hints read Left/Right; the
    // side page buttons (unhinted) walk the covers.
    const auto labels = mappedInput.mapLabels(hasContinueReading ? tr(STR_RESUME) : "", tr(STR_SELECT),
                                              tr(STR_DIR_LEFT), tr(STR_DIR_RIGHT));
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    renderer.displayBuffer(cleanInitialRefresh && !firstRenderDone ? HalDisplay::HALF_REFRESH
                                                                   : HalDisplay::FAST_REFRESH);
    // Slot heights are recorded during the draw above; a change (first layout
    // pass, orientation switch) means the paths must point at those sizes and
    // any missing thumbs must be generated. Refreshing the paths right away
    // lets the next pass draw already-cached thumbs before generation runs.
    const bool coverSpecChanged = coverGridUi->takeThumbHeightsChanged();
    if (coverSpecChanged) {
      coverGridUi->refreshCoverPaths();
      recentsLoaded = false;
    }
    if (!firstRenderDone) {
      firstRenderDone = true;
      requestUpdate();
    } else if (!recentsLoaded && !recentsLoading) {
      loadRecentCovers();
      coverGridUi->refreshCoverPaths();
      requestUpdate();
    }
    return;
  }
}

void HomeActivity::onSelectBook(const std::string& path) { activityManager.goToReader(path); }

void HomeActivity::onFileBrowserOpen() { activityManager.goToFileBrowser(); }

void HomeActivity::onRecentsOpen() { activityManager.goToRecentBooks(); }

void HomeActivity::onLibraryOpen() { activityManager.goToLibrary(); }

void HomeActivity::onHabitsOpen() { activityManager.goToHabits(); }

void HomeActivity::onSettingsOpen() { activityManager.goToSettings(); }

void HomeActivity::onFileTransferOpen() { activityManager.goToFileTransfer(); }

void HomeActivity::onOpdsBrowserOpen() { activityManager.goToBrowser(); }

void HomeActivity::ensureCarouselThumbs(const int index) {
  const int bookCount = static_cast<int>(recentBooks.size());
  if (bookCount <= 0) return;
  auto build = [this, bookCount](const int slot, const int height) {
    if (slot < 0 || slot >= bookCount) return;
    RecentBook& book = recentBooks[slot];
    if (!FsHelpers::hasEpubExtension(book.path) && !FsHelpers::hasXtcExtension(book.path)) return;
    if (shelfThumbReady(book, height)) return;
    buildShelfThumb(book, height);
  };
  build(index, AureliusShelf::heroThumbHeight());
  if (bookCount >= 3) {
    build((index + bookCount - 1) % bookCount, AureliusShelf::sideThumbHeight());
    build((index + 1) % bookCount, AureliusShelf::sideThumbHeight());
  } else if (bookCount == 2) {
    build(1 - index, AureliusShelf::sideThumbHeight());
  }
  if (bookCount > 1) build(index, AureliusShelf::sideThumbHeight());
}

void HomeActivity::noteCarouselMove(const int steps) {
  carouselBurst_ += steps < 1 ? 1 : steps;
  lastCarouselMoveMs_ = millis();
  ghostClean_ = false;
}

void HomeActivity::openBarFocus(const AureliusShelf::ShelfFocus focus) {
  if (focus == AureliusShelf::ShelfFocus::Files)
    onFileBrowserOpen();
  else if (focus == AureliusShelf::ShelfFocus::Goals)
    onHabitsOpen();
  else
    onSettingsOpen();
}
