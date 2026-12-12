#pragma once
#include <functional>
#include <vector>

#include "./AureliusShelf.h"
#include "./FileBrowserActivity.h"
#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "components/CoverGridHomeUi.h"
#include "util/ButtonNavigator.h"

struct Rect;

class HomeActivity final : public Activity {
  std::unique_ptr<CoverGridHomeUi> coverGridUi;
  ButtonNavigator buttonNavigator;
  int selectorIndex = 0;
  bool recentsLoading = false;
  bool recentsLoaded = false;
  bool firstRenderDone = false;
  bool hasOpdsServers = false;
  bool showBootGuardSkip = false;
  enum class HomeSurface { Shelf, History, Device, Files };
  HomeSurface surface_ = HomeSurface::Shelf;
  int historyIndex_ = 0;
  // Row on Device or Files; selectorIndex stays the shelf's book.
  int doorIndex_ = 0;
  // Files lists the crash report only while the card has one.
  bool hasCrashReport_ = false;
  int fileDoorRows() const { return hasCrashReport_ ? AureliusShelf::kFileDoorRows : AureliusShelf::kFileDoorRows - 1; }
  // Where Home stood when it last opened another screen; the next Home returns
  // there. Opening a book resets it to the shelf, where that book is first.
  struct Place {
    HomeSurface surface = HomeSurface::Shelf;
    int selector = 0;
    int doorIndex = 0;
    int gridOriginRow = 0;
    int historyIndex = 0;
    AureliusShelf::ShelfFocus focus = AureliusShelf::ShelfFocus::Cover;
  };
  static Place lastPlace_;
  bool hasContinueReading = false;
  // First fully visible grid row. Selection moves repaint cells, not the page.
  int gridOriginRow_ = 0;
  AureliusShelf::ShelfFocus shelfFocus_ = AureliusShelf::ShelfFocus::Cover;
  // The panel's book, its position, and the time left; read once on entry.
  AureliusShelf::NowReading nowReading_;
  bool libraryReloaded_ = false;
  // A full pass found a thumb (or a recorded failure) for every book; stop probing the card.
  bool thumbsSettled_ = false;
  bool gridPartial_ = false;
  // Consecutive carousel steps (button hold, swipe, or fling). A HALF clean
  // runs after a burst once the finger / button is released.
  int carouselBurst_ = 0;
  unsigned long lastCarouselMoveMs_ = 0;
  bool ghostClean_ = false;
  bool devicePartial_ = false;
  // Render task only: the cover and page last painted. A move repaints from
  // these, so moves made while a refresh is still running cannot leave a stale frame.
  int drawnSelection_ = -1;
  int drawnOrigin_ = 0;
  // Render task only: where the selection was last painted (a cover, the header, the panel, the bar).
  AureliusShelf::ShelfFocus drawnFocus_ = AureliusShelf::ShelfFocus::Cover;
  bool drawnFocusKnown_ = false;
  // A focus move waiting to be painted as the two regions it touches.
  bool focusPartial_ = false;
  std::vector<RecentBook> recentBooks;
  const HomeMenuItem initialMenuItem;
  const bool cleanInitialRefresh;

  // Cover grid tabs: File Browser, Library, OPDS (when configured), File transfer, Settings.
  static int menuItemToIndex(HomeMenuItem item, bool hasOpdsUrl) {
    int i = 0;
    if (item == HomeMenuItem::FILE_BROWSER) return i;
    ++i;
    if (item == HomeMenuItem::LIBRARY) return i;
    ++i;
    if (item == HomeMenuItem::OPDS_BROWSER) return hasOpdsUrl ? i : 0;
    if (hasOpdsUrl) ++i;
    if (item == HomeMenuItem::FILE_TRANSFER) return i;
    ++i;
    if (item == HomeMenuItem::SETTINGS_MENU) return i;
    return 0;
  }

  static HomeMenuItem indexToMenuItem(int idx, bool hasOpdsUrl) {
    int i = 0;
    if (idx == i++) return HomeMenuItem::FILE_BROWSER;
    if (idx == i++) return HomeMenuItem::LIBRARY;
    if (hasOpdsUrl && idx == i++) return HomeMenuItem::OPDS_BROWSER;
    if (idx == i++) return HomeMenuItem::FILE_TRANSFER;
    if (idx == i) return HomeMenuItem::SETTINGS_MENU;
    return HomeMenuItem::NONE;
  }
  void onSelectBook(const std::string& path);
  void onFileBrowserOpen();
  void onRecentsOpen();
  void onHabitsOpen();
  void onLibraryOpen();
  void onSettingsOpen();
  void onFileTransferOpen();
  void onOpdsBrowserOpen();

  int getMenuItemCount() const;
  void loadRecentBooks(int maxBooks);
  void loadRecentCovers();
  void fillCoverGridFromLibrary(int cap);
  void resolveGridCoverPaths();
  void loadGridCover(RecentBook& book, int height, bool& showingLoading, Rect& popupRect);
  void loadNowReading();
  void loadSelectedReading();
  int shelfCoverHeight() const;
  int thumbHeightForIndex(int index) const;
  bool shelfThumbReady(const RecentBook& book, int height) const;
  bool buildShelfThumb(RecentBook& book, int height);
  void ensureCarouselThumbs(int index);
  void noteCarouselMove(int steps);
  void openBarFocus(AureliusShelf::ShelfFocus focus);

 public:
  explicit HomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                        HomeMenuItem initialMenuItemValue = HomeMenuItem::NONE, bool cleanInitialRefresh = false)
      : Activity("Home", renderer, mappedInput),
        initialMenuItem(initialMenuItemValue),
        cleanInitialRefresh(cleanInitialRefresh) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isHomeActivity() const override { return true; }
  static void forgetPlace() { lastPlace_ = Place{}; }
};
