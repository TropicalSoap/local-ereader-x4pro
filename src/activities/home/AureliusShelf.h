#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "util/BookProgress.h"

class GfxRenderer;
struct RecentBook;

// Geometry of the approved shelf in design/main.html.
namespace AureliusShelf {

constexpr int kDeviceRows = 5;
constexpr int kFileDoorRows = 4;
constexpr int kHeaderH = 56;
constexpr int kHistoryTop = 124;
constexpr int kHistoryRowH = 64;
constexpr int kDoorTop = kHeaderH;
constexpr int kDoorRowH = 64;
constexpr int kPageHeadH = kHeaderH;
// Header plus the HUD telemetry strip when the theme is on; else kPageHeadH.
int pageHeadH();
constexpr int kTabH = 48;
constexpr int kActionRowH = 56;
// Kicker, title, author, meter, page line, and time left.
constexpr int kPanelMinH = 160;

// Cover grid: two whole rows of ~2:3 covers, as wide as the page allows. The
// now-reading panel fills the band under them; it and the Files / Settings
// bar are not part of a cell refresh.
constexpr int kGridCols = 3;
constexpr int kGridRows = 2;

// Hero-center carousel (mockup A). The selected cover is 280x370 with
// 154x208 neighbors peeking off the sides. Thumbs are generated taller
// than the slot so a 2:3 cover bleeds and is cropped, not letterboxed.
constexpr int kHeroW = 280;
constexpr int kHeroH = 370;
constexpr int kSideW = 154;
constexpr int kSideH = 208;
constexpr int kCarouselGap = 8;
constexpr int kDetailsGap = 20;
constexpr int kCarouselMinAir = 16;
// Filled / outlined page dots, radius and center-to-center pitch.
constexpr int kDotR = 6;
constexpr int kDotPitch = 20;
constexpr int kDotMaxCount = 8;

struct GridLayout {
  int cols = kGridCols;
  int cellW = 0;
  int cellH = 0;
  int gapX = 10;
  int gapY = 12;
  int originX = 0;
  int originY = 0;
  int fullRows = 1;
  int bottom = 0;  // just below the last visible row
  int panelX = 0;
  int panelY = 0;
  int panelW = 0;
  int panelH = 0;
  int barY = 0;
  int barH = kActionRowH;
};

// What the buttons have selected on the shelf. Up from the first row reaches
// the Library header (it opens History); Down from the last row the panel,
// then the bar.

enum class ShelfFocus : uint8_t { Cover, Header, Panel, Files, Goals, Settings };

inline constexpr int kBarSlots = 3;

inline bool shelfFocusOnBar(const ShelfFocus focus) {
  return focus == ShelfFocus::Files || focus == ShelfFocus::Goals || focus == ShelfFocus::Settings;
}

inline int barSlotX(const int slot, const int pageW) { return (pageW * slot) / kBarSlots; }

inline int barSlotW(const int slot, const int pageW) { return barSlotX(slot + 1, pageW) - barSlotX(slot, pageW); }

inline ShelfFocus barFocusForSlot(const int slot) {
  if (slot <= 0) return ShelfFocus::Files;
  if (slot == 1) return ShelfFocus::Goals;
  return ShelfFocus::Settings;
}

inline int barSlotForFocus(const ShelfFocus focus) {
  if (focus == ShelfFocus::Files) return 0;
  if (focus == ShelfFocus::Goals) return 1;
  return 2;
}

inline ShelfFocus barFocusAtX(const int x, const int pageW) {
  if (x < barSlotX(1, pageW)) return ShelfFocus::Files;
  if (x < barSlotX(2, pageW)) return ShelfFocus::Goals;
  return ShelfFocus::Settings;
}

inline ShelfFocus nextBarFocus(const ShelfFocus focus) {
  return barFocusForSlot((barSlotForFocus(focus) + 1) % kBarSlots);
}

inline ShelfFocus prevBarFocus(const ShelfFocus focus) {
  return barFocusForSlot((barSlotForFocus(focus) + kBarSlots - 1) % kBarSlots);
}

// The last-opened book and what the now-reading panel says about it. Filled
// once per Home entry from the recent list, its progress file, and the log.
struct NowReading {
  bool present = false;
  std::string path;
  std::string title;
  std::string author;
  BookPosition position;
  int percent = 0;
  int daysLeft = 0;  // at the reader's own pace; 0 when there is not enough history
};

GridLayout gridLayout(int pageW, int pageH);
// Thumbs are generated at the cell height so a 2:3 cover shows whole.
int coverHeight(int pageW, int pageH);
void clampGridOrigin(int& originRow, int index, int count, int cols, int fullRows);
// Tap hit for a visible cell. Returns -1 when the point is not on a cover.
int gridCellIndexAt(const GridLayout& grid, int originRow, int count, int x, int y);
// Repaint the selection change. A move inside the page fills only the old
// cell and the new cell. A row scroll fills the grid area.
void paintGridMove(GfxRenderer& renderer, const std::vector<RecentBook>& books, int oldIndex, int newIndex,
                   int originRow, bool pageChanged);
// Repaint a selection that moved between a cover, the header, the panel, and
// the bar: the place it left and the place it went, nothing else.
void paintFocusMove(GfxRenderer& renderer, const std::vector<RecentBook>& books, int index, int originRow,
                    ShelfFocus from, ShelfFocus to, const NowReading& now);

// Home layout is Carousel unless Settings has switched it back to the grid.
bool homeIsCarousel();

struct CarouselLayout {
  int heroX = 0;
  int heroY = 0;
  int heroW = kHeroW;
  int heroH = kHeroH;
  int sideW = kSideW;
  int sideH = kSideH;
  int sideY = 0;
  int leftX = 0;
  int rightX = 0;
  int detailsY = 0;
  int detailsX = 16;
  int detailsW = 0;
  int dotsY = 0;
  int bandY = 0;
  int bandH = 0;
  int barY = 0;
  int barH = kActionRowH;
  bool hasLeft = false;
  bool hasRight = false;
};

// A tap on the carousel: Hero, Left, Right, Details, or Miss (chrome is tested by Home).
enum class CarouselHit : int8_t { Miss = 0, Hero, Left, Right, Details };

int heroThumbHeight();
int sideThumbHeight();
// Reserved height under the hero for title (two lines), author, and
// progress rows, so the cover and title stay put when progress appears.
int reservedCarouselDetails(GfxRenderer& renderer);
CarouselLayout carouselLayout(int pageW, int pageH, int detailsH, int count, int index);
CarouselHit carouselHitAt(const CarouselLayout& layout, int x, int y);
void paintCarouselMove(GfxRenderer& renderer, const std::vector<RecentBook>& books, int index, const NowReading& now);
void paintCarouselFocusMove(GfxRenderer& renderer, const std::vector<RecentBook>& books, int index, ShelfFocus from,
                            ShelfFocus to, const NowReading& now);

// Packed 1-bpp RAM used by the on-screen cover cache (hero + peeks).
size_t coverCacheBytes();
void clearCoverCache();

// Percent is the later of the reader display and any goal. A book counts as
// reading once that percent is above zero, even when no goal exists.
struct ShelfBookState {
  int percent = 0;
  bool reading = false;
  bool finished = false;
};

ShelfBookState shelfBookState(const RecentBook& book);

int chromeContentTop(int settingsCategory);
// Top of Settings' tab strip: where drawSettingsChrome draws it and where taps are tested.
int settingsTabTop();
// The Settings header and its four category tabs, the selected one inverted.
void drawSettingsChrome(GfxRenderer& renderer, int settingsCategory, const char* const labels[4]);
void drawLibrary(GfxRenderer& renderer, const std::vector<RecentBook>& books, int index, int gridOriginRow,
                 ShelfFocus focus, const NowReading& now);
void drawDevice(GfxRenderer& renderer, int row, bool opdsServers);
// rows is kFileDoorRows with a crash report on the card, one fewer without.
void drawFileDoor(GfxRenderer& renderer, int row, int rows);
void drawPageHead(GfxRenderer& renderer, const char* title, bool settingsSubpage = false);
// The Device row, then the release notes.
int historyCount();
void drawHistory(GfxRenderer& renderer, int index);

}  // namespace AureliusShelf
