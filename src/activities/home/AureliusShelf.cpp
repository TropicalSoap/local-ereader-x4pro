#include "AureliusShelf.h"

#include <Bitmap.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LayoutProbe.h>
#include <Memory.h>
#include <ReadingCalendar.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>

#include "AureliusPerf.h"
#include "CrossPointSettings.h"
#include "GoalCopy.h"
#include "ReadingHeatmap.h"
#include "ReadingLog.h"
#include "RecentBooksStore.h"
#include "components/AureliusHud.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/TaskWatchdog.h"
namespace AureliusShelf {
namespace {
AureliusHud::Screen sHudScreen = AureliusHud::Screen::Library;

void inkText(GfxRenderer& renderer, const int font, const int x, const int y, const char* text, const bool black) {
  renderer.drawText(font, x, y, text, black);
}

void battery(GfxRenderer& renderer, const int x, const int y) {
  LAYOUT_PROBE_BATTERY(x, y, 24, 11);
  const int pct = powerManager.getBatteryPercentage();
  renderer.drawRect(x, y, 22, 11, true);
  renderer.fillRect(x + 22, y + 3, 2, 5, true);
  const int fill = pct <= 0 ? 0 : (pct * 18) / 100;
  if (fill > 0) renderer.fillRect(x + 2, y + 2, fill, 7, true);
}

std::string thumbPath(const RecentBook& book, const int height) {
  if (book.coverBmpPath.empty()) return {};
  std::string path = UITheme::getCoverThumbPath(book.coverBmpPath, height);
  if (!Storage.exists(path.c_str())) return {};
  return path;
}

// 1-bpp packed cache of the covers currently on screen (hero + two peeks,
// plus a couple of prefetch slots). Hits skip the SD decode on each paint.
struct CoverCache {
  static constexpr int kSlots = 5;
  struct Slot {
    bool used = false;
    uint32_t stamp = 0;
    int w = 0;
    int h = 0;
    size_t bytes = 0;
    std::string path;
    std::unique_ptr<uint8_t[]> bits;
  };
  Slot slots[kSlots];
  uint32_t clock = 0;
  size_t bytes() const {
    size_t n = 0;
    for (const auto& s : slots)
      if (s.used) n += s.bytes;
    return n;
  }
  static size_t packedBytes(const int w, const int h) {
    if (w <= 0 || h <= 0) return 0;
    return static_cast<size_t>((w + 7) / 8) * static_cast<size_t>(h);
  }
  static bool bitAt(const uint8_t* bits, const int w, const int x, const int y) {
    const int row = (w + 7) / 8;
    const int i = y * row + (x >> 3);
    return (bits[i] & (static_cast<uint8_t>(0x80) >> (x & 7))) != 0;
  }
  static void setBit(uint8_t* bits, const int w, const int x, const int y) {
    const int row = (w + 7) / 8;
    bits[y * row + (x >> 3)] |= static_cast<uint8_t>(0x80) >> (x & 7);
  }
  Slot* find(const std::string& path, const int w, const int h) {
    for (auto& s : slots) {
      if (s.used && s.w == w && s.h == h && s.path == path) return &s;
    }
    return nullptr;
  }
  Slot* evict() {
    int worst = 0;
    for (int i = 0; i < kSlots; ++i) {
      if (!slots[i].used) return &slots[i];
      if (slots[i].stamp < slots[worst].stamp) worst = i;
    }
    return &slots[worst];
  }
};

CoverCache gCoverCache;

void blitCoverBits(GfxRenderer& renderer, const int x, const int y, const int w, const int h, const uint8_t* bits,
                   const int imgW, const int imgH) {
  const int originX = x + (w - imgW) / 2;
  const int originY = y + (h - imgH) / 2;
  const int x0 = std::max(0, x - originX);
  const int x1 = std::min(imgW, x + w - originX);
  LAYOUT_PROBE_IMAGE(renderer, x, y, w, h);
  renderer.fillRect(x, y, w, h, false);
  for (int imgY = 0; imgY < imgH; ++imgY) {
    const int screenY = originY + imgY;
    if (screenY < y || screenY >= y + h || x0 >= x1) continue;
    int run = -1;
    for (int imgX = x0; imgX <= x1; ++imgX) {
      const bool ink = imgX < x1 && CoverCache::bitAt(bits, imgW, imgX, imgY);
      if (ink && run < 0) run = imgX;
      if (!ink && run >= 0) {
        renderer.fillRect(originX + run, screenY, imgX - run, 1, true);
        run = -1;
      }
    }
  }
}

bool paintCover(GfxRenderer& renderer, const int x, const int y, const int w, const int h, const std::string& path) {
  if (path.empty()) return false;
  resetTaskWatchdogIfSubscribed();
  for (auto& slot : gCoverCache.slots) {
    if (!slot.used || slot.path != path) continue;
    // The cached image is the BMP's native size; any cell that asked for this
    // path at this size can blit it. We key by path plus the stored img size,
    // so a hero thumb and a side thumb of the same book stay distinct.
    slot.stamp = ++gCoverCache.clock;
    blitCoverBits(renderer, x, y, w, h, slot.bits.get(), slot.w, slot.h);
    return true;
  }

  HalFile file;
  if (!Storage.openFileForRead("SHELF", path, file)) return false;
  Bitmap bitmap(file);
  if (bitmap.parseHeaders() != BmpReaderError::Ok || bitmap.getWidth() <= 0 || bitmap.getHeight() <= 0) {
    file.close();
    return false;
  }
  const int imgW = bitmap.getWidth();
  const int imgH = bitmap.getHeight();
  LOG_DBG("SHELF", "bmp %d x %d %s", imgW, imgH, path.c_str());
  if (imgW > 800 || imgH > 1200) {
    file.close();
    return false;
  }
  const size_t packed = CoverCache::packedBytes(imgW, imgH);
  const int outputRowSize = (imgW + 3) / 4;
  const auto scratchBytes = static_cast<size_t>(outputRowSize) + static_cast<size_t>(bitmap.getRowBytes());
  auto scratch = makeUniqueNoThrow<uint8_t[]>(scratchBytes);
  auto bits = makeUniqueNoThrow<uint8_t[]>(packed);
  if (!scratch || !bits) {
    file.close();
    return false;
  }
  std::memset(bits.get(), 0, packed);
  uint8_t* outputRow = scratch.get();
  uint8_t* rowBytes = outputRow + outputRowSize;
  const bool topDown = bitmap.isTopDown();
  for (int bmpY = 0; bmpY < imgH; ++bmpY) {
    if (bitmap.readNextRow(outputRow, rowBytes) != BmpReaderError::Ok) {
      file.close();
      return false;
    }
    const int destY = topDown ? bmpY : imgH - 1 - bmpY;
    for (int bmpX = 0; bmpX < imgW; ++bmpX) {
      const uint8_t val = static_cast<uint8_t>(outputRow[bmpX / 4] >> (6 - ((bmpX * 2) % 8))) & 0x3;
      if (val < 3) CoverCache::setBit(bits.get(), imgW, bmpX, destY);
    }
    if ((bmpY & 31) == 0) {
      resetTaskWatchdogIfSubscribed();
      delay(1);
    }
  }
  file.close();

  auto* slot = gCoverCache.find(path, imgW, imgH);
  if (!slot) slot = gCoverCache.evict();
  slot->used = true;
  slot->stamp = ++gCoverCache.clock;
  slot->w = imgW;
  slot->h = imgH;
  slot->bytes = packed;
  slot->path = path;
  slot->bits = std::move(bits);
  blitCoverBits(renderer, x, y, w, h, slot->bits.get(), imgW, imgH);
  return true;
}

// selected inverts the title half, the shelf header's tap zone.
void drawHeaderBar(GfxRenderer& renderer, const char* title, const bool selected = false) {
  if (AureliusHud::active()) {
    AureliusHud::drawHeader(renderer, sHudScreen, selected);
    return;
  }
  const int pageW = renderer.getScreenWidth();
  const int line = std::max(1, renderer.getLineHeight(UI_12_FONT_ID));
  const int textY = std::max(0, (kHeaderH - line) / 2);
  char batLabel[8];
  snprintf(batLabel, sizeof(batLabel), "%d%%", powerManager.getBatteryPercentage());
  const int batLabelW = renderer.getTextWidth(UI_10_FONT_ID, batLabel);
  const int iconX = pageW - 36;
  if (selected) renderer.fillRect(0, 0, pageW / 2, kHeaderH - 1, true);
  if (title && title[0]) {
    const int maxW = std::max(8, (selected ? pageW / 2 - 16 : iconX - 8 - batLabelW) - 24);
    const auto shown = renderer.truncatedText(UI_12_FONT_ID, title, maxW);
    inkText(renderer, UI_12_FONT_ID, 16, textY, shown.c_str(), !selected);
  }
  const int batLine = std::max(1, renderer.getLineHeight(UI_10_FONT_ID));
  battery(renderer, iconX, (kHeaderH - 11) / 2);
  inkText(renderer, UI_10_FONT_ID, iconX - 8 - batLabelW, std::max(0, (kHeaderH - batLine) / 2), batLabel, true);
  renderer.drawLine(0, kHeaderH - 1, pageW - 1, kHeaderH - 1, true);
}

void drawMeter(GfxRenderer& renderer, const int x, const int y, const int w, const int h, const int percent) {
  if (w < 4 || h < 3) return;
  int shown = percent;
  if (shown < 0) shown = 0;
  if (shown > 100) shown = 100;
  renderer.drawRect(x, y, w, h, true);
  const int fill = ((w - 2) * shown) / 100;
  if (fill > 0) renderer.fillRect(x + 1, y + 1, fill, h - 2, true);
}

}  // namespace

// Release notes under History's Device row; versions and notes stay as released.
const char* kReleases[][2] = {
    {"1.6.5-x4pro-r40", "Dev builds stay awake"},
    {"1.6.0-x4pro-r38", "A serial screenshot sends the whole frame"},
    {"1.6.0-x4pro-r37", "Long work feeds the watchdog"},
    {"1.6.0-x4pro-r36", "Sleep rotates three black stills"},
    {"1.6.0-x4pro-r35", "Sleep is a white orbit"},
    {"1.6.0-x4pro-r34", "Crash logs stay out of the library"},
    {"1.6.0-x4pro-r33", "Books use Noto Serif"},
    {"1.6.0-x4pro-r32", "The image is English only"},
    {"1.6.0-x4pro-r31", "Display SPI is 20 MHz again"},
    {"1.6.0-x4pro-r30", "CrossPoint develop is merged in"},
    {"1.6.0-x4pro-r29", "Loose books move into /Books"},
    {"1.6.0-x4pro-r28", "Long-press a highlight to delete it"},
    {"1.6.0-x4pro-r27", "Habits holds ten goal books"},
    {"1.6.0-x4pro-r26", "CSS parsing feeds the watchdog"},
    {"1.6.0-x4pro-r24", "Goal dates use a keypad"},
    {"1.6.0-x4pro-r23", "The crash screen names the reset"},
    {"1.6.0-x4pro-r22", "Recovery is Down at boot"},
    {"1.6.0-x4pro-r21", "Boot prints the version over USB"},
    {"1.6.0-x4pro-r20", "Each book can have a finish date"},
    {"1.6.0-x4pro-r19", "Orbit Home draws the week you read"},
    {"1.6.0-x4pro-r18", "Page turns are stored in the log"},
    {"1.6.0-x4pro-r17", "Recent Books wraps titles"},
    {"1.6.0-x4pro-r16", "Boot prints the crash report"},
    {"1.6.0-x4pro-r15", "The panel keeps its refresh setting"},
    {"1.6.0-x4pro-r14", "Clock sync no longer resets the reader"},
    {"1.6.0-x4pro-r13", "Boot prints the sleep diary"},
    {"1.6.0-x4pro-r12", "HALF cleanup runs every 3 fast pages"},
    {"1.6.0-x4pro-r11", "FAST page turns use the short update"},
    {"1.6.0-x4pro-r10", "Orbit chrome is paper again"},
    {"1.6.0-x4pro-r9", "Orbit chrome inverts"},
    {"1.6.0-x4pro-r8", "Orbit theme added"},
    {"1.6.0-x4pro-r7", "GitHub updates are off"},
    {"1.6.0-x4pro-r6", "Three crash-boots return home"},
    {"1.6.0-x4pro-r5", "A highlight can cross wrapped lines"},
    {"1.6.0-x4pro-r4", "Drag highlights one line"},
    {"1.6.0-x4pro-r3", "Page highlights and Next book"},
    {"1.6.0-x4pro-r2", "Official Wi-Fi updates are blocked"},
    {"1.6.0-x4pro-r1", "Sleep and wake write a diary line"},
};

ShelfBookState shelfBookState(const RecentBook& book) {
  ShelfBookState state;
  int stored = book.progressPercent;
  if (stored < 0) stored = 0;
  if (stored > 100) stored = 100;
  const ReadingGoal* goal = READING_LOG.goalFor(book.path.c_str());
  int goalPct = 0;
  bool goalFinished = false;
  if (goal) {
    goalFinished = goal->lastPercent >= 0.995f;
    goalPct = static_cast<int>(goal->lastPercent * 100.0f + 0.5f);
    if (goalPct < 0) goalPct = 0;
    if (goalPct > 100) goalPct = 100;
  }
  state.percent = stored > goalPct ? stored : goalPct;
  state.finished = state.percent >= 100 || goalFinished;
  if (state.finished) state.percent = 100;
  state.reading = !state.finished && (goal != nullptr || state.percent > 0);
  return state;
}

int chromeContentTop(const int settingsCategory) {
  if (AureliusHud::active()) {
    int top = AureliusHud::chromeTop(true);
    if (settingsCategory >= 0) top += kTabH;
    return top;
  }
  if (settingsCategory < 0) return kHeaderH;
  return kHeaderH + kTabH;
}

int settingsTabTop() { return AureliusHud::active() ? AureliusHud::chromeTop(true) : kHeaderH; }

void drawSettingsChrome(GfxRenderer& renderer, const int settingsCategory, const char* const labels[4]) {
  if (settingsCategory < 0) return;
  const int pageW = renderer.getScreenWidth();
  sHudScreen = AureliusHud::Screen::Settings;
  drawHeaderBar(renderer, tr(STR_SETTINGS_TITLE));
  const int tabY = settingsTabTop();
  if (AureliusHud::active()) {
    char tele[96];
    AureliusHud::formatSettingsTelemetry(tele, sizeof(tele));
    AureliusHud::drawTelemetry(renderer, kHeaderH + AureliusHud::tickHeight(), tele);
  }
  const int slot = pageW / 4;
  const int font = AureliusHud::active() ? AureliusHud::font12() : UI_12_FONT_ID;
  const int fontH = std::max(1, renderer.getLineHeight(font));
  const int textY = tabY + std::max(0, (kTabH - fontH) / 2);
  const auto pal = AureliusHud::active() ? AureliusHud::palette() : AureliusPalette{false, true};
  (void)pal;
  for (int i = 0; i < 4; ++i) {
    const int x = i * slot;
    const int w = (i == 3) ? pageW - x : slot;
    const bool on = i == settingsCategory;
    if (AureliusHud::active()) {
      if (on)
        renderer.fillRect(x, tabY, w, kTabH, pal.ink);
      else
        renderer.drawRect(x, tabY, w, kTabH, pal.ink);
      const char* label = labels[i] ? labels[i] : "";
      const int labelW = renderer.getTextWidth(font, label);
      const int labelX = x + std::max(4, (w - labelW) / 2);
      AureliusHud::text(renderer, font, labelX, textY, label, on);
    } else {
      if (on)
        renderer.fillRect(x, kHeaderH, w, kTabH, true);
      else
        renderer.drawRect(x, kHeaderH, w, kTabH, true);
      const char* label = labels[i] ? labels[i] : "";
      const int labelW = renderer.getTextWidth(UI_12_FONT_ID, label);
      const int labelX = x + std::max(4, (w - labelW) / 2);
      inkText(renderer, UI_12_FONT_ID, labelX, textY, label, !on);
    }
  }
}

namespace {

void restoreClip(GfxRenderer& renderer, const std::array<int, 4>& clip) {
  renderer.setClipRect(clip[0], clip[1], clip[2], clip[3]);
}

// UI_10 when a word of the title is wider than the card in UI_12, so a word
// is split only when it does not fit either.
int plainTitleFont(GfxRenderer& renderer, const char* title, const int maxW) {
  char word[64];
  size_t n = 0;
  for (const char* p = title;; ++p) {
    if (*p == ' ' || *p == '\0') {
      if (n > 0) {
        word[n] = '\0';
        if (renderer.getTextWidth(UI_12_FONT_ID, word) > maxW) return UI_10_FONT_ID;
        n = 0;
      }
      if (*p == '\0') return UI_12_FONT_ID;
    } else if (n + 1 < sizeof(word)) {
      word[n++] = *p;
    } else {
      return UI_10_FONT_ID;
    }
  }
}

// Designed stand-in for a book with no image. The title wraps on spaces and
// ellipsizes; the author stays in UI_10. No glyph scaling. bottomReserve
// keeps the author clear of the progress tick.
void drawPlainCover(GfxRenderer& renderer, const int x, const int y, const int w, const int h, const char* title,
                    const char* author, const int bottomReserve) {
  if (w < 16 || h < 16) return;
  renderer.fillRect(x, y, w, h, false);
  renderer.drawRect(x + 4, y + 4, w - 8, h - 8, true);
  const char* shownTitle = (title && title[0]) ? title : tr(STR_LIBRARY_UNKNOWN_TITLE);
  const char* shownAuthor = (author && author[0]) ? author : tr(STR_LIBRARY_UNKNOWN_AUTHOR);
  const int pad = 12;
  // Text spans the clip inside the frame; lines are centered, so most keep wider air.
  const int textW = std::max(8, w - 12);
  const int titleFont = plainTitleFont(renderer, shownTitle, textW);
  const int titleH = std::max(1, renderer.getLineHeight(titleFont));
  const int metaH = std::max(1, renderer.getLineHeight(UI_10_FONT_ID));
  const int authorY = y + h - pad - metaH - bottomReserve;
  const int titleTop = y + pad + 4;
  int maxLines = (authorY - 6 - titleTop) / titleH;
  if (maxLines < 1) maxLines = 1;
  if (maxLines > 5) maxLines = 5;
  const auto clip = renderer.getClipRect();
  renderer.setClipRect(x + 6, y + 6, std::max(1, w - 12), std::max(1, h - 12));
  resetTaskWatchdogIfSubscribed();
  const auto lines = renderer.wrappedText(titleFont, shownTitle, textW, maxLines);
  int textY = titleTop;
  for (const auto& line : lines) {
    if (textY + titleH > authorY - 4) break;
    const int lineW = renderer.getTextWidth(titleFont, line.c_str());
    inkText(renderer, titleFont, x + (w - lineW) / 2, textY, line.c_str(), true);
    textY += titleH;
  }
  const auto authorLine = renderer.truncatedText(UI_10_FONT_ID, shownAuthor, textW);
  const int authorW = renderer.getTextWidth(UI_10_FONT_ID, authorLine.c_str());
  if (authorY + metaH <= y + h - 4) {
    inkText(renderer, UI_10_FONT_ID, x + (w - authorW) / 2, authorY, authorLine.c_str(), true);
  }
  restoreClip(renderer, clip);
}

void drawProgressTick(GfxRenderer& renderer, const int x, const int y, const int w, const int h, const int percent) {
  if (percent <= 0 || w < 16 || h < 16) return;
  int shown = percent;
  if (shown > 100) shown = 100;
  const int tickY = y + h - 10;
  const int track = w - 16;
  const int fill = std::max(2, (track * shown) / 100);
  renderer.fillRect(x + 8, tickY, track, 4, false);
  renderer.fillRect(x + 8, tickY, fill, 4, true);
}

void drawGridCell(GfxRenderer& renderer, const GridLayout& grid, const RecentBook& book, const int col, const int row,
                  const bool selected) {
  const int x = grid.originX + col * (grid.cellW + grid.gapX);
  const int y = grid.originY + row * (grid.cellH + grid.gapY);
  if (y >= grid.bottom) return;
  const int w = grid.cellW;
  const int h = grid.cellH;
  const auto clip = renderer.getClipRect();
  renderer.setClipRect(x, y, w, h);
  const ShelfBookState state = shelfBookState(book);
  const std::string thumb = thumbPath(book, grid.cellH);
  if (!thumb.empty() && paintCover(renderer, x, y, w, h, thumb)) {
    LOG_DBG("SHELF", "decoded thumb %dx%d %s", w, h, book.title.c_str());
  } else {
    LOG_DBG("SHELF", "plain cover %s", book.title.c_str());
    drawPlainCover(renderer, x, y, w, h, book.title.c_str(), book.author.c_str(), state.percent > 0 ? 10 : 0);
  }
  drawProgressTick(renderer, x, y, w, std::max(16, h - 8), state.percent);
  // Official 11-grid and the panel sweeps fingerprint a 4px black frame and a
  // white gap at y+4. Draw that mark for the selected cover in every theme,
  // then add HUD brackets outside the cell.
  restoreClip(renderer, clip);
  if (selected && w > 16 && h > 16) {
    renderer.drawRect(x, y, w, h, 4, true);
    renderer.drawRect(x + 4, y + 4, w - 8, h - 8, 2, false);
    if (AureliusHud::active()) {
      AureliusHud::drawBracketFrame(renderer, x - 3, y - 3, w + 6, h + 6, AureliusHud::palette().ink, 14);
    }
  } else if (AureliusHud::active()) {
    renderer.drawRect(x, y, w, h, 1, AureliusHud::palette().ink);
  } else {
    renderer.drawRect(x, y, w, h, 1, true);
  }
}

void drawGridBar(GfxRenderer& renderer, const GridLayout& grid, const ShelfFocus focus) {
  const int pageW = renderer.getScreenWidth();
  const int y = grid.barY;
  const int h = grid.barH;
  const bool hud = AureliusHud::active();
  const auto pal = hud ? AureliusHud::palette() : AureliusPalette{false, true};
  const bool paper = hud ? pal.paper : false;
  const bool ink = hud ? pal.ink : true;
  renderer.fillRect(0, y, pageW, h, paper);
  if (shelfFocusOnBar(focus)) {
    const int slot = barSlotForFocus(focus);
    renderer.fillRect(barSlotX(slot, pageW), y, barSlotW(slot, pageW), h, ink);
  }
  renderer.drawLine(0, y, pageW - 1, y, ink);
  for (int s = 1; s < kBarSlots; ++s) {
    const int x = barSlotX(s, pageW);
    renderer.drawLine(x, y, x, y + h - 1, ink);
  }
  char labels[kBarSlots][32];
  auto up = [](const char* src, char* dst, size_t n) {
    size_t i = 0;
    for (; src[i] && i + 1 < n; ++i) {
      const char c = src[i];
      dst[i] = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 32) : c;
    }
    dst[i] = 0;
  };
  if (hud) {
    up(tr(STR_BROWSE_FILES), labels[0], sizeof(labels[0]));
    up(tr(STR_GOALS), labels[1], sizeof(labels[1]));
    up(tr(STR_SETTINGS_TITLE), labels[2], sizeof(labels[2]));
  } else {
    std::snprintf(labels[0], sizeof(labels[0]), "%s", tr(STR_BROWSE_FILES));
    std::snprintf(labels[1], sizeof(labels[1]), "%s", tr(STR_GOALS));
    std::snprintf(labels[2], sizeof(labels[2]), "%s", tr(STR_SETTINGS_TITLE));
  }
  const int font12 = hud ? AureliusHud::font12() : UI_12_FONT_ID;
  const int font10 = hud ? AureliusHud::font10() : UI_10_FONT_ID;
  int font = font12;
  for (int s = 0; s < kBarSlots; ++s) {
    if (renderer.getTextWidth(font12, labels[s]) > barSlotW(s, pageW) - 8) {
      font = font10;
      break;
    }
  }
  const int line = std::max(1, renderer.getLineHeight(font));
  const int textY = y + std::max(0, (h - line) / 2);
  for (int s = 0; s < kBarSlots; ++s) {
    const bool on = focus == barFocusForSlot(s);
    const int slotX = barSlotX(s, pageW);
    const int slotW = barSlotW(s, pageW);
    const int maxW = std::max(8, slotW - 8);
    const std::string shown = renderer.truncatedText(font, labels[s], maxW);
    const int tw = renderer.getTextWidth(font, shown.c_str());
    const int tx = slotX + std::max(4, (slotW - tw) / 2);
    if (hud)
      AureliusHud::text(renderer, font, tx, textY, shown.c_str(), on);
    else
      inkText(renderer, font, tx, textY, shown.c_str(), !on);
  }
}

// Time left at the reader's pace, else pages left, else percent left.
void formatLeft(const NowReading& now, char* out, const size_t n) {
  if (now.percent >= 100) {
    snprintf(out, n, "%s", tr(STR_NOW_READING_DONE));
  } else if (now.daysLeft == 1) {
    snprintf(out, n, "%s", tr(STR_NOW_READING_DAY_LEFT));
  } else if (now.daysLeft > 1) {
    snprintf(out, n, tr(STR_NOW_READING_DAYS_LEFT), now.daysLeft);
  } else if (now.position.hasPagesLeft && now.position.pagesLeft == 1) {
    snprintf(out, n, "%s", tr(STR_NOW_READING_PAGE_LEFT));
  } else if (now.position.hasPagesLeft && now.position.pagesLeft > 1) {
    snprintf(out, n, tr(STR_NOW_READING_PAGES_LEFT), static_cast<unsigned>(now.position.pagesLeft));
  } else if (now.percent <= 0 && now.position.page <= 0) {
    snprintf(out, n, "NOT STARTED");
  } else {
    snprintf(out, n, tr(STR_NOW_READING_PERCENT_LEFT), std::max(1, 100 - now.percent));
  }
}

// One panel about the last-opened book: what it is, how far along, how much is left.
void drawNowReading(GfxRenderer& renderer, const GridLayout& grid, const NowReading& now, const bool booksExist,
                    const bool selected) {
  const int x = grid.panelX;
  const int y = grid.panelY;
  const int w = grid.panelW;
  const int h = grid.panelH;
  if (w < 48 || h < 48) return;
  // White card, black type, so the now-reading copy and meter stay visible on
  // dark paper and still match the official ink fingerprints.
  renderer.fillRect(x, y, w, h, false);
  if (selected) {
    renderer.drawRect(x, y, w, h, 4, true);
    renderer.drawRect(x + 4, y + 4, w - 8, h - 8, 2, false);
    if (AureliusHud::active()) {
      AureliusHud::drawBracketFrame(renderer, x - 3, y - 3, w + 6, h + 6, true, 14);
    }
  } else {
    renderer.drawRect(x, y, w, h, 1, true);
  }
  const int textX = x + 16;
  const int textW = w - 32;
  const bool compact = h < 196;
  const int bottom = y + h - (compact ? 6 : 8);
  const int smallH = std::max(1, renderer.getLineHeight(UI_10_FONT_ID));
  const int bigH = std::max(1, renderer.getLineHeight(UI_12_FONT_ID));
  resetTaskWatchdogIfSubscribed();
  if (!now.present) {
    const auto head =
        renderer.truncatedText(UI_12_FONT_ID, booksExist ? tr(STR_NOW_READING_NONE) : tr(STR_LIBRARY_EMPTY), textW);
    const int blockH = booksExist ? bigH + 4 + smallH : bigH;
    const int top = y + std::max(8, (h - blockH) / 2);
    inkText(renderer, UI_12_FONT_ID, x + (w - renderer.getTextWidth(UI_12_FONT_ID, head.c_str())) / 2, top,
            head.c_str(), true);
    if (booksExist) {
      const auto hint = renderer.truncatedText(UI_10_FONT_ID, tr(STR_NOW_READING_HINT), textW);
      inkText(renderer, UI_10_FONT_ID, x + (w - renderer.getTextWidth(UI_10_FONT_ID, hint.c_str())) / 2, top + bigH + 4,
              hint.c_str(), true);
    }
    return;
  }
  int ty = y + (compact ? 6 : 10);
  inkText(renderer, UI_10_FONT_ID, textX, ty, tr(STR_NOW_READING), true);
  ty += smallH + (compact ? 0 : 2);
  const auto title = renderer.truncatedText(UI_12_FONT_ID, now.title.c_str(), textW, EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, textX, ty, title.c_str(), true, EpdFontFamily::BOLD);
  ty += bigH;
  if (!now.author.empty() && ty + smallH <= bottom) {
    const auto author = renderer.truncatedText(UI_10_FONT_ID, now.author.c_str(), textW);
    inkText(renderer, UI_10_FONT_ID, textX, ty, author.c_str(), true);
    ty += smallH;
  }
  ty += (compact ? 2 : 8);
  char line[64];
  if (ty + bigH <= bottom) {
    snprintf(line, sizeof(line), "%d%%", now.percent);
    const int pctW = renderer.getTextWidth(UI_12_FONT_ID, line);
    if (now.percent > 0) {
      drawMeter(renderer, textX, ty + (bigH - 10) / 2, std::max(8, textW - pctW - 12), 10, now.percent);
    }
    inkText(renderer, UI_12_FONT_ID, textX + textW - pctW, ty, line, true);
    ty += bigH + (compact ? 0 : 2);
  }
  if (now.position.page > 0 && now.position.pages > 0 && ty + smallH <= bottom) {
    snprintf(line, sizeof(line), now.position.inChapter ? tr(STR_NOW_READING_CHAPTER_PAGE) : tr(STR_NOW_READING_PAGE),
             now.position.page, now.position.pages);
    const auto shown = renderer.truncatedText(UI_10_FONT_ID, line, textW);
    inkText(renderer, UI_10_FONT_ID, textX, ty, shown.c_str(), true);
    ty += smallH + (compact ? 0 : 2);
  }
  if (ty + bigH <= bottom) {
    formatLeft(now, line, sizeof(line));
    const auto shown = renderer.truncatedText(UI_12_FONT_ID, line, textW);
    inkText(renderer, UI_12_FONT_ID, textX, ty, shown.c_str(), true);
  }
}

void drawVisibleCells(GfxRenderer& renderer, const GridLayout& grid, const std::vector<RecentBook>& books,
                      const int index, const int originRow) {
  const int count = static_cast<int>(books.size());
  const int cols = std::max(1, grid.cols);
  for (int slot = originRow * cols; slot < count; ++slot) {
    const int rel = slot - originRow * cols;
    const int row = rel / cols;
    const int col = rel % cols;
    if (row >= grid.fullRows) break;
    drawGridCell(renderer, grid, books[slot], col, row, slot == index);
  }
}

// The list scroll indicator's track and thumb, counted in rows.
void drawGridScroll(GfxRenderer& renderer, const GridLayout& grid, const int count, const int originRow) {
  const int cols = std::max(1, grid.cols);
  const int totalRows = (count + cols - 1) / cols;
  if (totalRows <= grid.fullRows) return;
  int bezelTop = 0;
  int bezelRight = 0;
  int bezelBottom = 0;
  int bezelLeft = 0;
  renderer.getOrientedViewableTRBL(&bezelTop, &bezelRight, &bezelBottom, &bezelLeft);
  constexpr int kTrackW = 3;
  const int x = renderer.getScreenWidth() - bezelRight - kTrackW;
  const int top = grid.originY;
  const int h = grid.fullRows * grid.cellH + (grid.fullRows - 1) * grid.gapY;
  renderer.fillRectDither(x, top, kTrackW, h, Color::LightGray);
  const int thumbH = std::max(12, h * grid.fullRows / totalRows);
  const int range = totalRows - grid.fullRows;
  const int shown = std::min(std::max(0, originRow), range);
  renderer.fillRect(x, top + (h - thumbH) * shown / range, kTrackW, thumbH, true);
}

}  // namespace

GridLayout gridLayout(const int pageW, const int pageH) {
  GridLayout grid;
  grid.cols = std::max(1, kGridCols);
  grid.barH = kActionRowH;
  grid.barY = std::max(kHeaderH, pageH - grid.barH);
  // In the Aurelius HUD, the top status strip sits at y=64..91; leave 4 px below
  // its hairline so the selected cell's outer brackets never cross it.
  grid.originY = AureliusHud::active() ? (AureliusHud::chromeTop(true) + 4) : (kHeaderH + 8);
  grid.gapX = 10;
  grid.gapY = 12;
  const int margin = 12;
  const int inner = std::max(grid.cols, pageW - margin * 2);
  grid.cellW = std::max(48, (inner - grid.gapX * (grid.cols - 1)) / grid.cols);
  grid.cellH = (grid.cellW * 3) / 2;
  // Whole rows only, at most kGridRows, and the panel keeps its height above the bar.
  const int gridH = std::max(1, grid.barY - kPanelMinH - grid.gapY - grid.originY);
  grid.fullRows = std::clamp((gridH + grid.gapY) / (grid.cellH + grid.gapY), 1, kGridRows);
  grid.bottom = grid.originY + grid.fullRows * grid.cellH + (grid.fullRows - 1) * grid.gapY;
  const int rowW = grid.cols * grid.cellW + (grid.cols - 1) * grid.gapX;
  grid.originX = std::max(0, (pageW - rowW) / 2);
  grid.panelX = grid.originX;
  grid.panelW = rowW;
  grid.panelY = grid.bottom + grid.gapY;
  grid.panelH = std::max(0, grid.barY - (AureliusHud::active() ? 6 : 10) - grid.panelY);
  return grid;
}

int coverHeight(const int pageW, const int pageH) { return gridLayout(pageW, pageH).cellH; }

void clampGridOrigin(int& originRow, const int index, const int count, const int cols, const int fullRows) {
  if (count <= 0 || cols < 1 || fullRows < 1) {
    originRow = 0;
    return;
  }
  int clamped = index;
  if (clamped < 0) clamped = 0;
  if (clamped >= count) clamped = count - 1;
  const int row = clamped / cols;
  const int lastRow = (count - 1) / cols;
  if (originRow < 0) originRow = 0;
  if (row < originRow) originRow = row;
  if (row >= originRow + fullRows) originRow = row - fullRows + 1;
  const int maxOrigin = lastRow - fullRows + 1;
  if (originRow > maxOrigin) originRow = std::max(0, maxOrigin);
  if (originRow < 0) originRow = 0;
}

int gridCellIndexAt(const GridLayout& grid, const int originRow, const int count, const int x, const int y) {
  if (count <= 0 || y < grid.originY || y >= grid.bottom) return -1;
  const int cols = std::max(1, grid.cols);
  const int strideX = grid.cellW + grid.gapX;
  const int strideY = grid.cellH + grid.gapY;
  if (strideX <= 0 || strideY <= 0) return -1;
  const int col = (x - grid.originX) / strideX;
  const int row = (y - grid.originY) / strideY;
  if (col < 0 || col >= cols || row < 0 || row >= grid.fullRows) return -1;
  const int localX = x - (grid.originX + col * strideX);
  const int localY = y - (grid.originY + row * strideY);
  if (localX < 0 || localX >= grid.cellW || localY < 0 || localY >= grid.cellH) return -1;
  const int index = (originRow + row) * cols + col;
  if (index < 0 || index >= count) return -1;
  return index;
}

void paintGridMove(GfxRenderer& renderer, const std::vector<RecentBook>& books, const int oldIndex, const int newIndex,
                   const int originRow, const bool pageChanged) {
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();
  const int count = static_cast<int>(books.size());
  const GridLayout grid = gridLayout(pageW, pageH);
  const bool hud = AureliusHud::active();
  const bool paper = hud ? AureliusHud::palette().paper : false;
  const int pad = hud ? 3 : 0;
  if (pageChanged) {
    renderer.fillRect(0, grid.originY - pad, pageW, std::max(1, grid.bottom - grid.originY + 2 * pad), paper);
    drawVisibleCells(renderer, grid, books, newIndex, originRow);
    drawGridScroll(renderer, grid, count, originRow);
    LOG_INF("SHELF", "grid page partial origin %d fast", originRow);
  } else {
    const int cols = std::max(1, grid.cols);
    const int indexes[2] = {oldIndex, newIndex};
    for (int n = 0; n < 2; ++n) {
      const int slot = indexes[n];
      if (slot < 0 || slot >= count) continue;
      if (n == 1 && slot == oldIndex) continue;
      const int rel = slot - originRow * cols;
      if (rel < 0) continue;
      const int row = rel / cols;
      const int col = rel % cols;
      if (row >= grid.fullRows) continue;
      const int x = grid.originX + col * (grid.cellW + grid.gapX);
      const int y = grid.originY + row * (grid.cellH + grid.gapY);
      renderer.fillRect(x - pad, y - pad, grid.cellW + 2 * pad, grid.cellH + 2 * pad, paper);
      drawGridCell(renderer, grid, books[slot], col, row, slot == newIndex);
    }
    LOG_INF("SHELF", "grid cell partial %d -> %d fast", oldIndex, newIndex);
  }
}

void paintFocusMove(GfxRenderer& renderer, const std::vector<RecentBook>& books, const int index, const int originRow,
                    const ShelfFocus from, const ShelfFocus to, const NowReading& now) {
  const int pageW = renderer.getScreenWidth();
  const GridLayout grid = gridLayout(pageW, renderer.getScreenHeight());
  const int count = static_cast<int>(books.size());
  const auto onBar = [](const ShelfFocus f) { return shelfFocusOnBar(f); };
  const auto paint = [&](const ShelfFocus place) {
    if (place == ShelfFocus::Cover) {
      const int rel = index - originRow * grid.cols;
      if (index < 0 || index >= count || rel < 0 || rel / grid.cols >= grid.fullRows) return;
      const int col = rel % grid.cols;
      const int row = rel / grid.cols;
      const bool hud = AureliusHud::active();
      const int pad = hud ? 3 : 0;
      renderer.fillRect(grid.originX + col * (grid.cellW + grid.gapX) - pad,
                        grid.originY + row * (grid.cellH + grid.gapY) - pad, grid.cellW + 2 * pad, grid.cellH + 2 * pad,
                        hud ? AureliusHud::palette().paper : false);
      drawGridCell(renderer, grid, books[index], col, row, to == ShelfFocus::Cover);
    } else if (place == ShelfFocus::Header) {
      renderer.fillRect(0, 0, pageW, kHeaderH - 1, AureliusHud::active() ? AureliusHud::palette().paper : false);
      drawHeaderBar(renderer, tr(STR_LIBRARY), to == ShelfFocus::Header);
    } else if (place == ShelfFocus::Panel) {
      const bool hud = AureliusHud::active();
      const int pad = hud ? 3 : 0;
      if (pad > 0) {
        renderer.fillRect(grid.panelX - pad, grid.panelY - pad, grid.panelW + 2 * pad, grid.panelH + 2 * pad,
                          AureliusHud::palette().paper);
      }
      drawNowReading(renderer, grid, now, count > 0, to == ShelfFocus::Panel);
    } else {
      drawGridBar(renderer, grid, to);
    }
  };
  paint(from);
  if (to != from && !(onBar(from) && onBar(to))) paint(to);
  LOG_INF("SHELF", "focus partial %d -> %d fast", static_cast<int>(from), static_cast<int>(to));
}

bool homeIsCarousel() { return SETTINGS.homeLayout != CrossPointSettings::HOME_GRID; }

size_t coverCacheBytes() { return gCoverCache.bytes(); }

void clearCoverCache() {
  for (auto& slot : gCoverCache.slots) {
    slot = CoverCache::Slot{};
  }
}

int heroThumbHeight() { return std::max(kHeroH, kHeroW * 5 / 3); }

int sideThumbHeight() { return std::max(kSideH, kSideW * 5 / 3); }

namespace {

int leftNeighbor(const int index, const int count) {
  if (count >= 3) return (index + count - 1) % count;
  if (count == 2 && index > 0) return 0;
  return -1;
}

int rightNeighbor(const int index, const int count) {
  if (count >= 3) return (index + 1) % count;
  if (count == 2 && index == 0) return 1;
  return -1;
}

bool showCarouselProgress(const NowReading& now) { return now.present && (now.percent > 0 || now.position.page > 0); }

void drawCarouselCover(GfxRenderer& renderer, const int x, const int y, const int w, const int h,
                       const RecentBook& book, const bool selected, const int thumbHeight) {
  if (w < 8 || h < 8) return;
  const auto clip = renderer.getClipRect();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();
  const int visX = std::max(0, x);
  const int visY = std::max(0, y);
  const int visR = std::min(pageW, x + w);
  const int visB = std::min(pageH, y + h);
  if (visR <= visX || visB <= visY) {
    restoreClip(renderer, clip);
    return;
  }
  renderer.setClipRect(visX, visY, visR - visX, visB - visY);
  const std::string thumb = thumbPath(book, thumbHeight);
  if (!thumb.empty() && paintCover(renderer, x, y, w, h, thumb)) {
    LOG_DBG("SHELF", "carousel cover %dx%d %s", w, h, book.title.c_str());
  } else {
    LOG_DBG("SHELF", "carousel plain %s", book.title.c_str());
    drawPlainCover(renderer, x, y, w, h, book.title.c_str(), book.author.c_str(), 0);
  }
  if (AureliusHud::active()) {
    if (w >= kHeroW - 2) {
      // Brackets sit outside the cover; drop the cover clip first.
      restoreClip(renderer, clip);
      AureliusHud::drawHeroMat(renderer, x, y, w, h, selected);
      return;
    }
    const auto pal = AureliusHud::palette();
    renderer.drawRect(x, y, w, h, 1, pal.ink);
  } else if (selected && w > 16 && h > 16) {
    renderer.drawRect(x, y, w, h, 4, true);
    renderer.drawRect(x + 4, y + 4, w - 8, h - 8, 2, false);
  } else {
    renderer.drawRect(x, y, w, h, 1, true);
  }
  restoreClip(renderer, clip);
}

int drawCarouselDetails(GfxRenderer& renderer, const NowReading& now, const int y, const int x0, const int textW,
                        const int index, const int count) {
  if (AureliusHud::active()) {
    char chapter[64] = "";
    char left[64] = "";
    if (now.present && now.position.page > 0 && now.position.pages > 0) {
      snprintf(chapter, sizeof(chapter),
               now.position.inChapter ? tr(STR_NOW_READING_CHAPTER_PAGE) : tr(STR_NOW_READING_PAGE), now.position.page,
               now.position.pages);
    }
    const bool started = showCarouselProgress(now);
    if (now.present && started) formatLeft(now, left, sizeof(left));
    const char* title = nullptr;
    const char* author = nullptr;
    int pct = -1;
    if (now.present) {
      title = now.title.empty() ? tr(STR_LIBRARY_UNKNOWN_TITLE) : now.title.c_str();
      author = now.author.empty() ? nullptr : now.author.c_str();
      if (started) pct = now.percent;
    }
    AureliusHud::drawRecord(renderer, y, x0, textW, title, author, pct, started, chapter, left, nullptr, index, count);
    return y + reservedCarouselDetails(renderer);
  }
  const int smallH = std::max(1, renderer.getLineHeight(UI_10_FONT_ID));
  const int bigH = std::max(1, renderer.getLineHeight(UI_12_FONT_ID));
  // Title occupies two reserved lines; author and progress start at fixed Y
  // so a one-line title or a missing meter does not move the cover or text.
  const int authorY = y + 2 * bigH + 8;
  const int progressY = authorY + smallH;
  const int bottom = progressY + 16 + bigH + 12 + smallH + 8 + bigH;
  if (!now.present || textW < 8) return bottom;
  const int pageW = renderer.getScreenWidth();
  const int cx = pageW / 2;
  const char* title = now.title.empty() ? tr(STR_LIBRARY_UNKNOWN_TITLE) : now.title.c_str();
  resetTaskWatchdogIfSubscribed();
  const auto titleLines = renderer.wrappedText(UI_12_FONT_ID, title, textW, 2, EpdFontFamily::BOLD);
  int ty = y;
  for (const auto& line : titleLines) {
    const int lineW = renderer.getTextWidth(UI_12_FONT_ID, line.c_str(), EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, cx - lineW / 2, ty, line.c_str(), true, EpdFontFamily::BOLD);
    ty += bigH;
  }
  if (!now.author.empty()) {
    const auto author = renderer.truncatedText(UI_10_FONT_ID, now.author.c_str(), textW);
    const int authorW = renderer.getTextWidth(UI_10_FONT_ID, author.c_str());
    inkText(renderer, UI_10_FONT_ID, cx - authorW / 2, authorY, author.c_str(), true);
  }
  if (!showCarouselProgress(now)) return bottom;
  ty = progressY + 16;
  char line[64];
  snprintf(line, sizeof(line), "%d%%", now.percent);
  const int pctW = renderer.getTextWidth(UI_12_FONT_ID, line);
  const int meterH = 10;
  drawMeter(renderer, x0, ty + (bigH - meterH) / 2, std::max(8, textW - pctW - 12), meterH, now.percent);
  inkText(renderer, UI_12_FONT_ID, x0 + textW - pctW, ty, line, true);
  ty += bigH + 12;
  if (now.position.page > 0 && now.position.pages > 0) {
    snprintf(line, sizeof(line), now.position.inChapter ? tr(STR_NOW_READING_CHAPTER_PAGE) : tr(STR_NOW_READING_PAGE),
             now.position.page, now.position.pages);
    const auto shown = renderer.truncatedText(UI_10_FONT_ID, line, textW);
    const int shownW = renderer.getTextWidth(UI_10_FONT_ID, shown.c_str());
    inkText(renderer, UI_10_FONT_ID, cx - shownW / 2, ty, shown.c_str(), true);
  }
  ty += smallH + 8;
  formatLeft(now, line, sizeof(line));
  const auto shown = renderer.truncatedText(UI_12_FONT_ID, line, textW);
  const int shownW = renderer.getTextWidth(UI_12_FONT_ID, shown.c_str());
  inkText(renderer, UI_12_FONT_ID, cx - shownW / 2, ty, shown.c_str(), true);
  return bottom;
}

void fillDot(GfxRenderer& renderer, const int cx, const int cy, const int r, const bool filled) {
  // A slightly loose radius (r^2 + r) keeps the disk round on a square grid.
  // Outlined dots punch a hole of r-2 so the ring reads as a full circle.
  const int outer2 = r * r + r;
  const int innerR = std::max(1, r - 2);
  const int inner2 = innerR * innerR + innerR;
  for (int dy = -r; dy <= r; ++dy) {
    for (int dx = -r; dx <= r; ++dx) {
      const int d2 = dx * dx + dy * dy;
      if (d2 > outer2) continue;
      if (!filled && d2 <= inner2) continue;
      renderer.drawPixel(cx + dx, cy + dy, true);
    }
  }
}

void drawCarouselDots(GfxRenderer& renderer, const int cx, const int y, const int count, const int selected) {
  if (AureliusHud::active()) {
    // Position is shown as NN / MM in the RECORD block so a 12-book library
    // does not sprout a crowded pip row.
    return;
  }
  if (count <= 1) return;
  const int d = kDotR * 2 + 1;
  const int pageW = renderer.getScreenWidth();
  if (count > kDotMaxCount || (count - 1) * kDotPitch + d > pageW - 32) {
    char buf[20];
    snprintf(buf, sizeof(buf), "%d / %d", selected + 1, count);
    const int w = renderer.getTextWidth(UI_10_FONT_ID, buf);
    inkText(renderer, UI_10_FONT_ID, cx - w / 2, y, buf, true);
    return;
  }
  const int total = (count - 1) * kDotPitch + d;
  int x = cx - total / 2 + kDotR;
  const int cy = y + kDotR;
  for (int i = 0; i < count; ++i) {
    fillDot(renderer, x, cy, kDotR, i == selected);
    x += kDotPitch;
  }
}

void drawCarouselBand(GfxRenderer& renderer, const std::vector<RecentBook>& books, int index, const NowReading& now,
                      const bool heroSelected) {
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();
  const int count = static_cast<int>(books.size());
  const int textW = std::max(8, pageW - 32);
  if (count <= 0) {
    const auto msg = renderer.truncatedText(UI_12_FONT_ID, tr(STR_LIBRARY_EMPTY), textW);
    const int barY = std::max(kHeaderH, pageH - kActionRowH);
    const int midY = kHeaderH + std::max(0, (barY - kHeaderH - renderer.getLineHeight(UI_12_FONT_ID)) / 2);
    inkText(renderer, UI_12_FONT_ID, (pageW - renderer.getTextWidth(UI_12_FONT_ID, msg.c_str())) / 2, midY, msg.c_str(),
            true);
    return;
  }
  if (index < 0) index = 0;
  if (index >= count) index = count - 1;
  const int detailsH = reservedCarouselDetails(renderer);
  const CarouselLayout layout = carouselLayout(pageW, pageH, detailsH, count, index);
  const int left = leftNeighbor(index, count);
  const int right = rightNeighbor(index, count);
  const auto clip = renderer.getClipRect();
  renderer.setClipRect(0, layout.bandY, pageW, layout.bandH);
  if (left >= 0) {
    drawCarouselCover(renderer, layout.leftX, layout.sideY, layout.sideW, layout.sideH, books[left], false,
                      sideThumbHeight());
  }
  if (right >= 0) {
    drawCarouselCover(renderer, layout.rightX, layout.sideY, layout.sideW, layout.sideH, books[right], false,
                      sideThumbHeight());
  }
  drawCarouselCover(renderer, layout.heroX, layout.heroY, layout.heroW, layout.heroH, books[index], heroSelected,
                    heroThumbHeight());
  restoreClip(renderer, clip);
  drawCarouselDetails(renderer, now, layout.detailsY, layout.detailsX, layout.detailsW, index, count);
  drawCarouselDots(renderer, pageW / 2, layout.dotsY, count, index);
}

}  // namespace

int reservedCarouselDetails(GfxRenderer& renderer) {
  if (AureliusHud::active()) {
    return AureliusHud::recordHeight(renderer);
  }
  const int smallH = std::max(1, renderer.getLineHeight(UI_10_FONT_ID));
  const int bigH = std::max(1, renderer.getLineHeight(UI_12_FONT_ID));
  return 2 * bigH + 8 + smallH + 16 + bigH + 12 + smallH + 8 + bigH;
}

CarouselLayout carouselLayout(const int pageW, const int pageH, const int detailsH, const int count, const int index) {
  CarouselLayout layout;
  layout.barH = kActionRowH;
  layout.barY = std::max(kHeaderH, pageH - layout.barH);
  layout.bandY = AureliusHud::active() ? AureliusHud::chromeTop(true) : kHeaderH;
  layout.bandH = std::max(1, layout.barY - layout.bandY);
  layout.heroW = kHeroW;
  layout.heroH = kHeroH;
  layout.sideW = kSideW;
  layout.sideH = kSideH;
  layout.detailsX = 16;
  layout.detailsW = std::max(8, pageW - 32);
  const int dotsH = (AureliusHud::active() || count <= 1) ? 0 : 16 + (kDotR * 2 + 1);
  const int stackH = layout.heroH + kDetailsGap + detailsH + dotsH;
  const int topAir = std::max(kCarouselMinAir, (layout.bandH - stackH) / 2);
  layout.heroY = layout.bandY + topAir;
  layout.heroX = (pageW - layout.heroW) / 2;
  layout.sideY = layout.heroY + (layout.heroH - layout.sideH) / 2;
  layout.leftX = layout.heroX - kCarouselGap - layout.sideW;
  layout.rightX = layout.heroX + layout.heroW + kCarouselGap;
  layout.detailsY = layout.heroY + layout.heroH + kDetailsGap;
  layout.dotsY = layout.detailsY + detailsH + (count > 1 ? 16 : 0);
  layout.hasLeft = leftNeighbor(index, count) >= 0;
  layout.hasRight = rightNeighbor(index, count) >= 0;
  return layout;
}

CarouselHit carouselHitAt(const CarouselLayout& layout, const int x, const int y) {
  auto inside = [](int px, int py, int rx, int ry, int rw, int rh) {
    return px >= rx && px < rx + rw && py >= ry && py < ry + rh;
  };
  if (inside(x, y, layout.heroX, layout.heroY, layout.heroW, layout.heroH)) return CarouselHit::Hero;
  if (layout.hasLeft &&
      inside(x, y, std::max(0, layout.leftX), layout.sideY, layout.sideW + std::min(0, layout.leftX), layout.sideH))
    return CarouselHit::Left;
  if (layout.hasRight && inside(x, y, layout.rightX, layout.sideY, layout.sideW, layout.sideH))
    return CarouselHit::Right;
  if (y >= layout.detailsY && y < layout.barY && x >= 0) return CarouselHit::Details;
  return CarouselHit::Miss;
}

void paintCarouselMove(GfxRenderer& renderer, const std::vector<RecentBook>& books, const int index,
                       const NowReading& now) {
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();
  const int barY = std::max(kHeaderH, pageH - kActionRowH);
  const int bandY = AureliusHud::active() ? AureliusHud::chromeTop(true) : kHeaderH;
  renderer.fillRect(0, bandY, pageW, std::max(1, barY - bandY),
                    AureliusHud::active() ? AureliusHud::palette().paper : false);
  drawCarouselBand(renderer, books, index, now, true);
  LOG_INF("SHELF", "carousel move %d/%d fast", index + 1, static_cast<int>(books.size()));
}

void paintCarouselFocusMove(GfxRenderer& renderer, const std::vector<RecentBook>& books, const int index,
                            const ShelfFocus from, const ShelfFocus to, const NowReading& now) {
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();
  const int count = static_cast<int>(books.size());
  const int textW = std::max(8, pageW - 32);
  const int detailsH = reservedCarouselDetails(renderer);
  const CarouselLayout layout = carouselLayout(pageW, pageH, detailsH, count, index);
  const auto onBar = [](const ShelfFocus f) { return shelfFocusOnBar(f); };
  const auto paint = [&](const ShelfFocus place) {
    if (place == ShelfFocus::Cover) {
      if (count > 0 && index >= 0 && index < count) {
        const bool hud = AureliusHud::active();
        const int pad = hud ? 3 : 0;
        renderer.fillRect(layout.heroX - pad, layout.heroY - pad, layout.heroW + 2 * pad, layout.heroH + 2 * pad,
                          hud ? AureliusHud::palette().paper : false);
        drawCarouselCover(renderer, layout.heroX, layout.heroY, layout.heroW, layout.heroH, books[index],
                          to == ShelfFocus::Cover, heroThumbHeight());
      }
    } else if (place == ShelfFocus::Header) {
      renderer.fillRect(0, 0, pageW, kHeaderH - 1, AureliusHud::active() ? AureliusHud::palette().paper : false);
      drawHeaderBar(renderer, tr(STR_LIBRARY), to == ShelfFocus::Header);
    } else {
      drawGridBar(renderer, gridLayout(pageW, pageH), to);
    }
  };
  paint(from);
  if (to != from && !(onBar(from) && onBar(to))) paint(to);
  LOG_INF("SHELF", "carousel focus %d -> %d fast", static_cast<int>(from), static_cast<int>(to));
}

void drawLibrary(GfxRenderer& renderer, const std::vector<RecentBook>& books, int index, const int gridOriginRow,
                 const ShelfFocus focus, const NowReading& now) {
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();
  const int count = static_cast<int>(books.size());
  if (AureliusHud::active()) {
    int finished = 0;
    for (const auto& book : books) {
      if (shelfBookState(book).percent >= 100) ++finished;
    }
    AureliusHud::noteLibraryStats(count, finished);
  }
  if (count == 0) index = 0;
  if (index < 0) index = 0;
  if (count > 0 && index >= count) index = count - 1;
  if (homeIsCarousel()) {
    sHudScreen = AureliusHud::Screen::Library;
    drawHeaderBar(renderer, tr(STR_LIBRARY), focus == ShelfFocus::Header);
    if (AureliusHud::active()) {
      char tele[96];
      AureliusHud::formatHomeTelemetry(renderer, tele, sizeof(tele));
      AureliusHud::drawTelemetry(renderer, AureliusShelf::kHeaderH + AureliusHud::tickHeight(), tele);
    }
    drawCarouselBand(renderer, books, index, now, focus == ShelfFocus::Cover);
    const GridLayout bar = gridLayout(pageW, pageH);
    drawGridBar(renderer, bar, focus);
    LOG_INF("SHELF", "carousel books %d index %d focus %d", count, index, static_cast<int>(focus));
    return;
  }
  const GridLayout grid = gridLayout(pageW, pageH);
  int origin = gridOriginRow;
  clampGridOrigin(origin, index, count, grid.cols, grid.fullRows);

  sHudScreen = AureliusHud::Screen::Library;
  drawHeaderBar(renderer, tr(STR_LIBRARY), focus == ShelfFocus::Header);
  if (AureliusHud::active()) {
    char tele[96];
    AureliusHud::formatHomeTelemetry(tele, sizeof(tele));
    AureliusHud::drawTelemetry(renderer, AureliusShelf::kHeaderH + AureliusHud::tickHeight(), tele);
  }
  // One selection on screen: the cover frame gives way while the header, the panel, or the bar has it.
  drawVisibleCells(renderer, grid, books, focus == ShelfFocus::Cover ? index : -1, origin);
  drawGridScroll(renderer, grid, count, origin);
  drawNowReading(renderer, grid, now, count > 0, focus == ShelfFocus::Panel);
  drawGridBar(renderer, grid, focus);
  LOG_INF("SHELF", "grid cols %d cell %dx%d fullRows %d books %d origin %d", grid.cols, grid.cellW, grid.cellH,
          grid.fullRows, count, origin);
}

namespace {

// A full-width row: separator on top, title and note centered as one block.
void drawTwoLineRow(GfxRenderer& renderer, const int y, const int h, const char* title, const char* note,
                    const bool selected) {
  const int pageW = renderer.getScreenWidth();
  if (selected) renderer.fillRect(0, y, pageW, h, true);
  renderer.drawLine(0, y, pageW - 1, y, true);
  constexpr int kLineGap = 2;
  const int titleH = renderer.getLineHeight(UI_12_FONT_ID);
  const int noteH = renderer.getLineHeight(UI_10_FONT_ID);
  const int top = y + std::max(1, (h - titleH - kLineGap - noteH) / 2);
  inkText(renderer, UI_12_FONT_ID, 16, top, title, !selected);
  const auto shown = renderer.truncatedText(UI_10_FONT_ID, note, pageW - 32);
  inkText(renderer, UI_10_FONT_ID, 16, top + titleH + kLineGap, shown.c_str(), !selected);
}

}  // namespace

int historyCount() { return 1 + static_cast<int>(sizeof(kReleases) / sizeof(kReleases[0])); }

void drawHistory(GfxRenderer& renderer, int index) {
  const int count = historyCount();
  if (index < 0) index = 0;
  if (index >= count) index = count - 1;
  if (AureliusHud::active()) {
    sHudScreen = AureliusHud::Screen::History;
    AureliusHud::fillPaper(renderer);
    AureliusHud::drawHeader(renderer, AureliusHud::Screen::History);
    char tele[96];
    char detail[24] = "";
    if (count > 0) std::snprintf(detail, sizeof(detail), "%d ITEM%s", count, count == 1 ? "" : "S");
    AureliusHud::formatStatusTelemetry(tele, sizeof(tele), detail[0] ? detail : nullptr);
    AureliusHud::drawTelemetry(renderer, AureliusShelf::kHeaderH + AureliusHud::tickHeight(), tele);
    int y = AureliusHud::listTop() - 22;
    AureliusHud::drawSection(renderer, y, "NAV");
    y = AureliusHud::listTop();
    const int h = AureliusHud::listRowHeight();
    const int window = std::max(1, (renderer.getScreenHeight() - y) / h);
    int first = index - 1;
    if (first < 0) first = 0;
    if (first + window > count) first = count - window;
    if (first < 0) first = 0;
    for (int row = first; row < count && row < first + window; ++row) {
      const char* title = row == 0 ? tr(STR_SHELF_DEVICE) : kReleases[row - 1][0];
      const char* note = row == 0 ? tr(STR_DOOR_DEVICE_NOTE) : kReleases[row - 1][1];
      AureliusHud::MenuRow item{};
      item.icon = row == 0 ? AureliusHud::Icon::Device : AureliusHud::Icon::Book;
      item.title = title;
      item.subtitle = note;
      item.status = row == 0 ? "OPEN" : nullptr;
      item.number = row + 1;
      item.selected = row == index;
      AureliusHud::drawMenuRow(renderer, y + (row - first) * h, h, item);
    }
    return;
  }
  char heading[48];
  snprintf(heading, sizeof(heading), "< %s", tr(STR_SHELF_HISTORY));
  drawHeaderBar(renderer, heading);
  const int kickerY = kHeaderH + 6;
  const int kickerH = std::max(1, renderer.getLineHeight(UI_10_FONT_ID));
  inkText(renderer, UI_10_FONT_ID, 16, kickerY, tr(STR_SHELF_RELEASES), true);
  inkText(renderer, UI_12_FONT_ID, 16, kickerY + kickerH + 2, tr(STR_SHELF_PRODUCT), true);
  const int window = (renderer.getScreenHeight() - kHistoryTop) / kHistoryRowH;
  int first = index - 1;
  if (first < 0) first = 0;
  if (first + window > count) first = count - window;
  if (first < 0) first = 0;
  for (int row = first; row < count && row < first + window; ++row) {
    const int y = kHistoryTop + (row - first) * kHistoryRowH;
    const char* title = row == 0 ? tr(STR_SHELF_DEVICE) : kReleases[row - 1][0];
    const char* note = row == 0 ? tr(STR_DOOR_DEVICE_NOTE) : kReleases[row - 1][1];
    drawTwoLineRow(renderer, y, kHistoryRowH, title, note, row == index);
  }
}

void drawDevice(GfxRenderer& renderer, int row, const bool opdsServers) {
  // Catalog opens the OPDS browser when a server is set up, otherwise the library list.
  const char* labels[kDeviceRows] = {tr(STR_SHELF_FILES), tr(STR_GOALS),
                                     opdsServers ? tr(STR_CATALOG) : tr(STR_LIBRARY), tr(STR_FILE_TRANSFER),
                                     tr(STR_SETTINGS_TITLE)};
  const char* notes[kDeviceRows] = {tr(STR_DOOR_FILES_NOTE), tr(STR_DOOR_GOALS_NOTE),
                                    opdsServers ? tr(STR_DOOR_CATALOG_NOTE) : tr(STR_DOOR_LIBRARY_NOTE),
                                    tr(STR_DOOR_TRANSFER_NOTE), tr(STR_DOOR_SETTINGS_NOTE)};
  if (row < 0) row = 0;
  if (row >= kDeviceRows) row = kDeviceRows - 1;
  if (AureliusHud::active()) {
    sHudScreen = AureliusHud::Screen::Device;
    AureliusHud::drawDeviceTiles(renderer, row, opdsServers);
    return;
  }
  char heading[48];
  snprintf(heading, sizeof(heading), "< %s", tr(STR_SHELF_DEVICE));
  drawHeaderBar(renderer, heading);
  for (int i = 0; i < kDeviceRows; ++i) {
    drawTwoLineRow(renderer, kDoorTop + i * kDoorRowH, kDoorRowH, labels[i], notes[i], i == row);
  }
}

void drawFileDoor(GfxRenderer& renderer, int row, const int rows) {
  const char* labels[kFileDoorRows] = {tr(STR_LIBRARY_TAB_RECENT), tr(STR_SD_CARD), tr(STR_SCREENSHOTS),
                                       "crash_report.txt"};
  const char* notes[kFileDoorRows] = {tr(STR_DOOR_RECENT_NOTE), tr(STR_DOOR_SD_NOTE), tr(STR_DOOR_SCREENSHOTS_NOTE),
                                      tr(STR_DOOR_CRASH_NOTE)};
  const int shown = std::min(std::max(1, rows), kFileDoorRows);
  if (row < 0) row = 0;
  if (row >= shown) row = shown - 1;
  if (AureliusHud::active()) {
    sHudScreen = AureliusHud::Screen::Files;
    AureliusHud::fillPaper(renderer);
    AureliusHud::drawHeader(renderer, AureliusHud::Screen::Files);
    char tele[96];
    AureliusHud::formatStatusTelemetry(tele, sizeof(tele), "FILES");
    AureliusHud::drawTelemetry(renderer, AureliusShelf::kHeaderH + AureliusHud::tickHeight(), tele);
    AureliusHud::drawSection(renderer, AureliusHud::listTop() - 22, "STORAGE");
    const int y0 = AureliusHud::listTop();
    const int h = AureliusHud::listRowHeight();
    const AureliusHud::Icon icons[kFileDoorRows] = {AureliusHud::Icon::Recent, AureliusHud::Icon::Sd,
                                                    AureliusHud::Icon::Screenshot, AureliusHud::Icon::Crash};
    for (int i = 0; i < shown; ++i) {
      AureliusHud::MenuRow item{};
      item.icon = icons[i];
      item.title = labels[i];
      item.subtitle = notes[i];
      item.status = nullptr;
      item.number = i + 1;
      item.selected = i == row;
      AureliusHud::drawMenuRow(renderer, y0 + i * h, h, item);
    }
    return;
  }
  char heading[48];
  snprintf(heading, sizeof(heading), "< %s", tr(STR_SHELF_FILES));
  drawHeaderBar(renderer, heading);
  for (int i = 0; i < shown; ++i) {
    drawTwoLineRow(renderer, kDoorTop + i * kDoorRowH, kDoorRowH, labels[i], notes[i], i == row);
  }
}

int pageHeadH() { return AureliusHud::active() ? AureliusHud::chromeTop(true) : kHeaderH; }

void drawPageHead(GfxRenderer& renderer, const char* title, bool settingsSubpage) {
  if (AureliusHud::active()) {
    if (title && std::strcmp(title, tr(STR_GOALS)) == 0)
      sHudScreen = AureliusHud::Screen::Goals;
    else if (settingsSubpage || (title && std::strcmp(title, tr(STR_SETTINGS_TITLE)) == 0))
      sHudScreen = AureliusHud::Screen::Settings;
    else if (title && std::strcmp(title, tr(STR_FILE_TRANSFER)) == 0)
      sHudScreen = AureliusHud::Screen::Transfer;
    char label[32];
    AureliusHud::headerLabel(title, label, sizeof(label), settingsSubpage);
    AureliusHud::drawHeaderTitle(renderer, label);
    char tele[96];
    if (title && std::strcmp(title, tr(STR_GOALS)) == 0)
      AureliusHud::formatGoalsTelemetry(tele, sizeof(tele));
    else if (title && std::strcmp(title, tr(STR_SETTINGS_TITLE)) == 0)
      AureliusHud::formatSettingsTelemetry(tele, sizeof(tele));
    else
      AureliusHud::formatGenericTelemetry(tele, sizeof(tele), title);
    AureliusHud::drawTelemetry(renderer, kHeaderH + AureliusHud::tickHeight(), tele);
    return;
  }
  char heading[64];
  snprintf(heading, sizeof(heading), "< %s", title ? title : "");
  drawHeaderBar(renderer, heading);
}

}  // namespace AureliusShelf
