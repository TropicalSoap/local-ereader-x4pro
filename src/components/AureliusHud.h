#pragma once

#include <GfxRenderer.h>
#include <HalDisplay.h>

#include <cstddef>
#include <cstdint>

// Aurelius HUD chrome: one drawing path for Dark and Light styles.
// Ink is a paper/ink palette (true = black, false = white). Covers stay
// ordinary black-on-white images on either paper.
//
// Refresh policy (UC8179): do not add FULL refreshes beyond the reader's
// existing periodic full refresh. Entering a screen uses HALF (clears
// ghosting from the previous frame, including light-to-dark transitions).
// Intra-screen moves (carousel, tiles, list focus) use FAST. Leaving a
// dark screen into the reader (white page and bands on both styles) also uses
// the activity's first-frame HALF. Night Mode is drawn explicitly; the
// global framebuffer invert is disabled while this theme is active.

struct AureliusPalette {
  bool paper;  // fill / clear color
  bool ink;    // strokes and text
};

namespace AureliusHud {

enum class Icon : uint8_t {
  Folder,
  Flag,
  Book,
  Catalog,
  Transfer,
  Settings,
  Wifi,
  Screenshot,
  Device,
  Crash,
  Recent,
  Sd,
  Night,
  Mark,
};

enum class Screen : uint8_t {
  Library,
  History,
  Device,
  Files,
  Settings,
  Goals,
  Transfer,
  Reader,
  ReaderMenu,
  Finished,
  Sleep,
};

struct MenuRow {
  Icon icon;
  const char* title;
  const char* status;    // right-aligned; may be null
  const char* subtitle;  // optional second line; may be null
  int number;            // 1-based, 0 hides the index
  bool selected;
};

bool active();
bool darkStyle();  // Dark setting (not Night Mode)
AureliusPalette palette();
uint8_t clearByte();  // value for GfxRenderer::clearScreen matching paper
// Reading-page chrome (head band, foot band, folio): white paper on both styles,
// dark only in Night Mode. Menus and other screens keep palette().
AureliusPalette readerPalette(bool night);

int font10();
int font12();
int font16();

int headerHeight();
int tickHeight();
int telemetryHeight();
int chromeTop(bool withTelemetry);

void fillPaper(GfxRenderer& renderer);
void text(GfxRenderer& renderer, int font, int x, int y, const char* s, bool invert = false);
// Stack ellipsis; never allocates. Returns bytes written (excluding NUL).
int fitText(GfxRenderer& renderer, int font, const char* src, char* dst, size_t dstN, int maxWidth);

void drawMark(GfxRenderer& renderer, int cx, int cy, int size, bool ink);
void drawIcon(GfxRenderer& renderer, int x, int y, Icon icon, bool ink, int size = 16);
void drawBattery(GfxRenderer& renderer, int x, int y, bool ink, int pct);
void drawTicks(GfxRenderer& renderer, int y, bool ink);
void drawHeader(GfxRenderer& renderer, Screen screen, bool selected = false);
void drawHeaderTitle(GfxRenderer& renderer, const char* titleSuffix, bool selected = false);
// Short caps label for "AURELIUS // LABEL". Known pages get a stable name of their
// own; unknown titles are uppercased. settingsFallback is for generic Settings subpages.
void headerLabel(const char* title, char* out, size_t n, bool settingsFallback = false);
void drawTelemetry(GfxRenderer& renderer, int y, const char* line);
// Same strip with a right-aligned label (Library sort); the left line is fitted
// into what the label leaves.
void drawTelemetry(GfxRenderer& renderer, int y, const char* line, const char* right);
void drawSection(GfxRenderer& renderer, int y, const char* name);
void drawSectionRight(GfxRenderer& renderer, int y, const char* name, const char* rightLabel, int pad = 16);
void drawBracketFrame(GfxRenderer& renderer, int x, int y, int w, int h, bool ink, int arm = 12);
void drawSegmentedBar(GfxRenderer& renderer, int x, int y, int w, int h, int pct, bool ink);
void drawSquarePips(GfxRenderer& renderer, int cx, int y, int count, int selected, bool ink);
void drawMenuRow(GfxRenderer& renderer, int y, int h, const MenuRow& row);
int menuRowHeight();

void noteBookCount(int n);
void noteLibraryStats(int books, int finished);
void formatHomeTelemetry(char* buf, size_t n);
void formatHomeTelemetry(GfxRenderer& renderer, char* buf, size_t n);
void formatDeviceTelemetry(char* buf, size_t n);
// The strip under the header never shows the battery (the header does): one battery level per page.
// Generic: "// TITLE" in capitals, or empty without a title.
void formatGenericTelemetry(char* buf, size_t n, const char* title = nullptr);
// Shared "DETAIL" line. detail may be null or empty (a blank strip).
void formatStatusTelemetry(char* buf, size_t n, const char* detail);
void formatSettingsTelemetry(char* buf, size_t n);
void formatLibraryTelemetry(char* buf, size_t n);
void formatLibraryTelemetry(GfxRenderer& renderer, char* buf, size_t n);
void formatGoalsTelemetry(char* buf, size_t n);

// 2x3 Device tiles. Indices 0-4 are selectable; 5 is the mark tile.
int deviceTileCount();   // 6
int deviceSelectable();  // 5
void deviceTileRect(GfxRenderer& renderer, int index, int& x, int& y, int& w, int& h);
void drawDeviceTiles(GfxRenderer& renderer, int selected, bool opdsServers);
bool deviceTileAt(GfxRenderer& renderer, int px, int py, int& index);
void moveDeviceTile(int& selected, int dx, int dy);
void paintDeviceTileMove(GfxRenderer& renderer, int from, int to, bool opdsServers);

void drawRecord(GfxRenderer& renderer, int y, int x, int w, const char* title, const char* author, int percent,
                bool started, const char* chapterLine, const char* leftLine, const char* accessLine, int index,
                int count);
int recordHeight(GfxRenderer& renderer);

// White (ink) mat plus outside bracket corners around a hero cover.
void drawHeroMat(GfxRenderer& renderer, int x, int y, int w, int h, bool selected);

void drawSplash(GfxRenderer& renderer, const char* version);
// Sleep / idle image only. Does not touch GPIO or power rails.
void drawSleepScreen(GfxRenderer& renderer);

// Reader HUD. Drawn with readerPalette(night): white bands on both styles,
// dark only in Night Mode.
void drawReaderHeadBand(GfxRenderer& renderer, int chapterNumber, const char* bookTitle, bool night,
                        const char* chapterTitle = nullptr);
// Pixels the foot band leaves for its centred readout between the battery group
// and the percent, both measured exactly as drawReaderFootBand draws them.
int readerFootCenterRoom(GfxRenderer& renderer, bool showBattery, bool showBatteryPercent, const char* percent);
void drawReaderFootBand(GfxRenderer& renderer, int bandTop, int bandBottom, int ruleY, int baseline, bool showBattery,
                        bool showBatteryPercent, const char* chapterPage, const char* percent, int progress,
                        int barHeight, bool night);

void paintSpicyRows(GfxRenderer& renderer, int y, const MenuRow* rows, int count);

// Full-width HUD tab strip (selected = ink fill / paper text). `caret` is
// -1 (none), 0 (up), or 1 (down) and is drawn on the selected tab only.
int tabHeight();
void drawTabStrip(GfxRenderer& renderer, int y, const char* const* labels, int count, int selected, int caret = -1);

int listTop();
int listRowHeight();
// Below the HUD chrome when the theme is on; otherwise the caller's fallback
// (usually metrics.topPadding + metrics.headerHeight).
int contentTop(int fallback);

HalDisplay::RefreshMode firstFrameRefresh();
HalDisplay::RefreshMode moveRefresh();

// Refresh-policy tag for logs / documentation. Never returns FULL.
const char* refreshName(HalDisplay::RefreshMode mode);

}  // namespace AureliusHud
