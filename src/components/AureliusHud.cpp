#include "components/AureliusHud.h"

#include <AureliusPerf.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>
#include <I18nKeys.h>
#include <LayoutProbe.h>
#include <Memory.h>
#include <ReadingCalendar.h>
#include <Txt.h>
#include <WiFi.h>
#include <Xtc.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "HudRows.h"
#include "ReadingHeatmap.h"
#include "ReadingLog.h"
#include "RecentBooksStore.h"
#include "activities/reader/ProgressFile.h"
#include "components/AureliusMarkBitmaps.h"
#include "components/ChapterKicker.h"
#include "components/HomeTelemetry.h"
#include "components/ReaderReadout.h"
#include "components/SleepExLibrisLayout.h"
#include "fontIds.h"

#ifndef CROSSPOINT_VERSION
#define CROSSPOINT_VERSION "dev"
#endif

namespace AureliusHud {
namespace {

constexpr int kHeaderH = 56;
constexpr int kTickH = 8;
constexpr int kTeleH = 28;
constexpr int kIcon = 16;
constexpr int kPad = 16;
constexpr int kRowH = HudRows::kRowH;
constexpr int kTileGap = 8;

const char* screenLabel(Screen screen) {
  switch (screen) {
    case Screen::Library:
      return "LIBRARY";
    case Screen::History:
      return "HISTORY";
    case Screen::Device:
      return "DEVICE";
    case Screen::Files:
      return "FILES";
    case Screen::Settings:
      return "SETTINGS";
    case Screen::Goals:
      return "GOALS";
    case Screen::Transfer:
      return "TRANSFER";
    case Screen::Reader:
      return "READER";
    case Screen::ReaderMenu:
      return "READER";
    case Screen::Finished:
      return "FINISHED";
    case Screen::Sleep:
      return "EX LIBRIS";
  }
  return "AURELIUS";
}

void shortVersion(char* buf, size_t n) {
  const char* v = CROSSPOINT_VERSION;
  if (v == nullptr) v = "dev";
  // Drop a leading 'v' and stop at space or overly long branch names.
  if (v[0] == 'v' || v[0] == 'V') ++v;
  std::snprintf(buf, n, "%s", v);
  // Keep the readout to one HUD_10 line (~16 glyphs).
  constexpr size_t kMax = 16;
  if (std::strlen(buf) > kMax) {
    buf[kMax - 1] = '\0';
    buf[kMax - 2] = '.';
    buf[kMax - 3] = '.';
    buf[kMax - 4] = '.';
  }
}

int batteryPct() { return static_cast<int>(powerManager.getBatteryPercentage()); }

bool wifiUp() { return WiFi.status() == WL_CONNECTED; }

int sNotedBooks = -1;
int sNotedFinished = -1;
int bookCount() {
  if (sNotedBooks >= 0) return sNotedBooks;
  return RECENT_BOOKS.getCount();
}

int finishedCount() {
  if (sNotedFinished >= 0) return sNotedFinished;
  int n = 0;
  for (const auto& book : RECENT_BOOKS.getBooks()) {
    if (book.progressPercent >= 100) ++n;
  }
  return n;
}

int goalCount() { return static_cast<int>(READING_LOG.getGoals().size()); }

void circle(GfxRenderer& r, int cx, int cy, int rad, bool ink) {
  if (rad <= 0) return;
  int x = rad;
  int y = 0;
  int err = 0;
  while (x >= y) {
    r.drawPixel(cx + x, cy + y, ink);
    r.drawPixel(cx + y, cy + x, ink);
    r.drawPixel(cx - y, cy + x, ink);
    r.drawPixel(cx - x, cy + y, ink);
    r.drawPixel(cx - x, cy - y, ink);
    r.drawPixel(cx - y, cy - x, ink);
    r.drawPixel(cx + y, cy - x, ink);
    r.drawPixel(cx + x, cy - y, ink);
    y += 1;
    if (err <= 0) err += 2 * y + 1;
    if (err > 0) {
      x -= 1;
      err -= 2 * x + 1;
    }
  }
}

void leaf(GfxRenderer& r, int x, int y, int dx, int dy, bool ink) {
  // Small diamond leaf used on the large mark only.
  r.drawLine(x, y, x + dx, y + dy / 2, ink);
  r.drawLine(x + dx, y + dy / 2, x, y + dy, ink);
  r.drawLine(x, y, x - 1, y + dy / 2, ink);
  r.drawLine(x - 1, y + dy / 2, x, y + dy, ink);
}

}  // namespace

bool active() { return SETTINGS.uiTheme == CrossPointSettings::AURELIUS; }

bool darkStyle() { return active() && SETTINGS.aureliusStyle == CrossPointSettings::AURELIUS_DARK; }

AureliusPalette palette() {
  if (darkStyle()) return AureliusPalette{true, false};
  return AureliusPalette{false, true};
}

uint8_t clearByte() { return palette().paper ? 0x00 : 0xFF; }

AureliusPalette readerPalette(const bool night) {
  // The reading page is white on both styles, so its head and foot bands are
  // too: black ink on white paper, no solid black bars. Night Mode inverts the
  // whole page and keeps the dark chrome.
  return night ? AureliusPalette{true, false} : AureliusPalette{false, true};
}

int font10() { return HUD_10_FONT_ID; }
int font12() { return HUD_12_FONT_ID; }
int font16() { return HUD_16_FONT_ID; }

int headerHeight() { return kHeaderH; }
int tickHeight() { return kTickH; }
int telemetryHeight() { return kTeleH; }
int chromeTop(bool withTelemetry) { return kHeaderH + kTickH + (withTelemetry ? kTeleH : 0); }

void fillPaper(GfxRenderer& renderer) {
  const auto p = palette();
  renderer.fillRect(0, 0, renderer.getScreenWidth(), renderer.getScreenHeight(), p.paper);
}

void text(GfxRenderer& renderer, int font, int x, int y, const char* s, bool invert) {
  if (s == nullptr || s[0] == '\0') return;
  const auto p = palette();
  const bool black = invert ? p.paper : p.ink;
  renderer.drawText(font, x, y, s, black);
}

namespace {

// True when every non-ASCII codepoint in `s` has a glyph in `font`. The HUD
// fonts carry Latin-1 plus punctuation; anything else would draw as holes.
bool fontCovers(const GfxRenderer& renderer, int font, const char* s) {
  const auto& fonts = renderer.getFontMap();
  const auto it = fonts.find(font);
  if (it == fonts.end()) return false;
  const unsigned char* p = reinterpret_cast<const unsigned char*>(s);
  while (*p) {
    uint32_t cp = *p;
    int extra = 0;
    if (cp >= 0xF0) {
      cp &= 0x07;
      extra = 3;
    } else if (cp >= 0xE0) {
      cp &= 0x0F;
      extra = 2;
    } else if (cp >= 0xC0) {
      cp &= 0x1F;
      extra = 1;
    } else if (cp >= 0x80) {
      return false;  // stray continuation byte
    }
    ++p;
    for (int i = 0; i < extra; ++i, ++p) {
      if ((*p & 0xC0) != 0x80) return false;
      cp = (cp << 6) | (*p & 0x3F);
    }
    if (cp >= 0x80 && !it->second.hasCodepoint(cp)) return false;
  }
  return true;
}

}  // namespace

int fitText(GfxRenderer& renderer, int font, const char* src, char* dst, size_t dstN, int maxWidth) {
  if (dst == nullptr || dstN == 0) return 0;
  dst[0] = '\0';
  if (src == nullptr) return 0;
  if (maxWidth <= 0) return 0;
  if (renderer.getTextWidth(font, src) <= maxWidth) {
    std::snprintf(dst, dstN, "%s", src);
    return static_cast<int>(std::strlen(dst));
  }
  // Copy as much UTF-8 as fits, then append an ASCII ellipsis.
  const char* ell = "...";
  const int ellW = renderer.getTextWidth(font, ell);
  if (ellW > maxWidth || dstN < 4) {
    std::snprintf(dst, dstN, "%s", ell);
    return static_cast<int>(std::strlen(dst));
  }
  size_t out = 0;
  const size_t cap = dstN - 1;
  const unsigned char* p = reinterpret_cast<const unsigned char*>(src);
  while (*p && out + 3 < cap) {
    size_t adv = 1;
    if ((*p & 0x80) == 0)
      adv = 1;
    else if ((*p & 0xE0) == 0xC0)
      adv = 2;
    else if ((*p & 0xF0) == 0xE0)
      adv = 3;
    else if ((*p & 0xF8) == 0xF0)
      adv = 4;
    if (out + adv + 3 > cap) break;
    char trial[128];
    if (out + adv + 3 >= sizeof(trial)) break;
    std::memcpy(trial, dst, out);
    std::memcpy(trial + out, p, adv);
    trial[out + adv] = '\0';
    std::strcat(trial, ell);
    if (renderer.getTextWidth(font, trial) > maxWidth) break;
    std::memcpy(dst + out, p, adv);
    out += adv;
    p += adv;
  }
  std::memcpy(dst + out, ell, 4);
  return static_cast<int>(out + 3);
}

void drawMark(GfxRenderer& renderer, int cx, int cy, int size, bool ink) {
  if (size < 8) size = 8;
  const AureliusMarkBitmap* mark = aureliusMarkFor(size);
  if (mark == nullptr || mark->bits == nullptr) return;
  const int w = mark->width;
  const int h = mark->height;
  const int x0 = cx - w / 2;
  const int y0 = cy - h / 2;
  const int rowB = (w + 7) / 8;
  for (int y = 0; y < h; ++y) {
    const uint8_t* row = mark->bits + y * rowB;
    for (int x = 0; x < w; ++x) {
      if (row[x / 8] & static_cast<uint8_t>(0x80 >> (x % 8))) {
        renderer.drawPixel(x0 + x, y0 + y, ink);
      }
    }
  }
}

void drawIcon(GfxRenderer& renderer, int x, int y, Icon icon, bool ink, int size) {
  if (size < 12) size = 12;
  const int s = size;
  switch (icon) {
    case Icon::Folder: {
      renderer.drawRect(x, y + s / 4, s, s * 3 / 4, ink);
      renderer.fillRect(x, y + s / 8, s / 2, s / 4, ink);
      break;
    }
    case Icon::Flag: {
      renderer.drawLine(x + 2, y, x + 2, y + s, ink);
      renderer.fillRect(x + 3, y + 1, s - 5, s / 2, ink);
      break;
    }
    case Icon::Book: {
      renderer.drawRect(x + 2, y, s - 4, s, ink);
      renderer.drawLine(x + 4, y + 3, x + 4, y + s - 3, ink);
      renderer.drawLine(x + 6, y + s / 3, x + s - 5, y + s / 3, ink);
      break;
    }
    case Icon::Catalog: {
      renderer.drawRect(x, y + 2, s - 6, s - 2, ink);
      renderer.drawRect(x + 3, y, s - 6, s - 2, ink);
      renderer.drawRect(x + 6, y + 2, s - 6, s - 2, ink);
      break;
    }
    case Icon::Transfer: {
      // Two opposing arrows.
      renderer.drawLine(x, y + s / 3, x + s - 2, y + s / 3, ink);
      renderer.drawLine(x + s - 6, y + s / 3 - 4, x + s - 2, y + s / 3, ink);
      renderer.drawLine(x + s - 6, y + s / 3 + 4, x + s - 2, y + s / 3, ink);
      renderer.drawLine(x + 2, y + 2 * s / 3, x + s, y + 2 * s / 3, ink);
      renderer.drawLine(x + 2, y + 2 * s / 3, x + 6, y + 2 * s / 3 - 4, ink);
      renderer.drawLine(x + 2, y + 2 * s / 3, x + 6, y + 2 * s / 3 + 4, ink);
      break;
    }
    case Icon::Settings: {
      circle(renderer, x + s / 2, y + s / 2, s / 5, ink);
      for (int i = 0; i < 6; ++i) {
        // 6 ticks around the hub, every 60 degrees, approximated on a grid.
        const int dx[] = {0, 4, 4, 0, -4, -4};
        const int dy[] = {-5, -2, 2, 5, 2, -2};
        renderer.drawLine(x + s / 2, y + s / 2, x + s / 2 + dx[i] * s / 16, y + s / 2 + dy[i] * s / 16, ink);
      }
      break;
    }
    case Icon::Wifi: {
      circle(renderer, x + s / 2, y + s - 3, 1, ink);
      renderer.drawLine(x + 3, y + s / 2, x + s / 2, y + 3, ink);
      renderer.drawLine(x + s - 3, y + s / 2, x + s / 2, y + 3, ink);
      renderer.drawLine(x + 6, y + s / 2 + 2, x + s / 2, y + 7, ink);
      renderer.drawLine(x + s - 6, y + s / 2 + 2, x + s / 2, y + 7, ink);
      break;
    }
    case Icon::Screenshot: {
      renderer.drawRect(x + 1, y + 3, s - 2, s - 6, ink);
      renderer.fillRect(x + s / 2 - 2, y, 4, 3, ink);
      circle(renderer, x + s / 2, y + s / 2, 3, ink);
      break;
    }
    case Icon::Device: {
      renderer.drawRect(x + 3, y, s - 6, s, ink);
      renderer.drawLine(x + s / 2 - 2, y + s - 3, x + s / 2 + 2, y + s - 3, ink);
      break;
    }
    case Icon::Crash: {
      renderer.drawLine(x + 2, y + 2, x + s - 2, y + s - 2, ink);
      renderer.drawLine(x + s - 2, y + 2, x + 2, y + s - 2, ink);
      renderer.drawRect(x + 1, y + 1, s - 2, s - 2, ink);
      break;
    }
    case Icon::Recent: {
      circle(renderer, x + s / 2, y + s / 2, s / 2 - 1, ink);
      renderer.drawLine(x + s / 2, y + s / 2, x + s / 2, y + 3, ink);
      renderer.drawLine(x + s / 2, y + s / 2, x + s - 3, y + s / 2, ink);
      break;
    }
    case Icon::Sd: {
      renderer.drawRect(x + 3, y + 1, s - 6, s - 2, ink);
      renderer.drawLine(x + 5, y + 1, x + 7, y - 1, ink);
      renderer.drawLine(x + 5, y + s / 3, x + s - 5, y + s / 3, ink);
      break;
    }
    case Icon::Night: {
      circle(renderer, x + s / 2 + 1, y + s / 2, s / 3 + 1, ink);
      // Cut a crescent by overdrawing paper-color? Caller may be inverted;
      // stroke a second offset circle instead.
      for (int i = 0; i < 8; ++i) renderer.drawPixel(x + s / 2 + 4, y + s / 2 - 3 + i, ink);
      break;
    }
    case Icon::Mark: {
      drawMark(renderer, x + s / 2, y + s / 2, s, ink);
      break;
    }
  }
}

void drawBattery(GfxRenderer& renderer, int x, int y, bool ink, int pct) {
  LAYOUT_PROBE_BATTERY(x, y, 24, 11);
  renderer.drawRect(x, y, 22, 11, ink);
  renderer.fillRect(x + 22, y + 3, 2, 5, ink);
  const int fill = pct <= 0 ? 0 : (pct * 18) / 100;
  if (fill > 0) renderer.fillRect(x + 2, y + 2, fill, 7, ink);
}

void drawTicks(GfxRenderer& renderer, int y, bool ink) {
  // Hairline only. The 4/16 ruler notches used to live in this 8 px band;
  // the band is kept as a spacer so grid covers still start at y=64.
  const int w = renderer.getScreenWidth();
  renderer.drawLine(0, y, w - 1, y, ink);
}

void headerLabel(const char* title, char* out, size_t n, bool settingsFallback) {
  if (!out || n == 0) return;
  out[0] = '\0';
  if (title == nullptr) title = "";

  const struct {
    StrId id;
    const char* label;
  } kKnown[] = {
      {StrId::STR_LIBRARY, "LIBRARY"},
      {StrId::STR_LIBRARY_TITLE_UNSORTED, "LIBRARY"},
      {StrId::STR_GOALS, "GOALS"},
      {StrId::STR_GOAL_BY_DATE, "FINISH DATE"},
      {StrId::STR_GOAL_PICK_BOOK, "PICK A BOOK"},
      {StrId::STR_SETTINGS_TITLE, "SETTINGS"},
      {StrId::STR_FILE_TRANSFER, "TRANSFER"},
      {StrId::STR_MENU_RECENT_BOOKS, "RECENT"},
      {StrId::STR_LIGHT, "LIGHT"},
      {StrId::STR_SLEEP, "SLEEP"},
      {StrId::STR_WIFI_NETWORKS, "WI-FI"},
      {StrId::STR_USB_DRIVE, "USB DRIVE"},
      {StrId::STR_CALIBRE_WIRELESS, "CALIBRE"},
      {StrId::STR_GO_TO_PERCENT, "GO TO %"},
      {StrId::STR_LANGUAGE, "LANGUAGE"},
      {StrId::STR_KEYBOARD_LAYOUTS, "KEYBOARDS"},
      {StrId::STR_CLOCK, "CLOCK"},
      {StrId::STR_TIMEZONE, "TIME ZONE"},
      {StrId::STR_HOME_BUTTON, "HOME BUTTON"},
      {StrId::STR_KOREADER_SYNC, "KOREADER"},
      {StrId::STR_OPDS_SERVERS, "OPDS"},
      {StrId::STR_OPDS_BROWSER, "OPDS"},
      {StrId::STR_ADD_SERVER, "ADD SERVER"},
  };
  for (const auto& row : kKnown) {
    const char* known = I18n::getInstance().get(row.id);
    if (known && title[0] && std::strcmp(title, known) == 0) {
      std::snprintf(out, n, "%s", row.label);
      return;
    }
  }
  if (std::strcmp(title, "About") == 0) {
    std::snprintf(out, n, "ABOUT");
    return;
  }
  if (settingsFallback) {
    std::snprintf(out, n, "SETTINGS");
    return;
  }

  // Uppercase a fallback, keeping spaces, %, and hyphens.
  size_t w = 0;
  for (const char* p = title; *p && w + 1 < n; ++p) {
    const unsigned char c = static_cast<unsigned char>(*p);
    if (c >= 'a' && c <= 'z')
      out[w++] = static_cast<char>(c - 'a' + 'A');
    else if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '%' || c == '-')
      out[w++] = static_cast<char>(c);
    else if (c == '?' || c == '!' || c == '.' || c == ':' || c == ',')
      continue;
    else if (w > 0 && out[w - 1] != ' ')
      out[w++] = ' ';
  }
  while (w > 0 && out[w - 1] == ' ') --w;
  out[w] = '\0';
}

void drawHeaderTitle(GfxRenderer& renderer, const char* titleSuffix, bool selected) {
  const auto p = palette();
  const int w = renderer.getScreenWidth();
  renderer.fillRect(0, 0, w, kHeaderH, selected ? p.ink : p.paper);
  const bool ink = selected ? p.paper : p.ink;
  drawMark(renderer, 18, kHeaderH / 2, 21, ink);
  char title[48];
  std::snprintf(title, sizeof(title), "AURELIUS // %s", (titleSuffix && titleSuffix[0]) ? titleSuffix : "");
  const int pct = batteryPct();
  char bat[8];
  std::snprintf(bat, sizeof(bat), "%d%%", pct);
  const int bw = renderer.getTextWidth(font10(), bat);
  const int iconX = w - kPad - 24;
  const int maxTitleW = std::max(32, iconX - 16 - bw - 44);
  char fitTitle[48];
  fitText(renderer, font12(), title, fitTitle, sizeof(fitTitle), maxTitleW);
  const int fh = renderer.getLineHeight(font12());
  text(renderer, font12(), 44, std::max(0, (kHeaderH - fh) / 2), fitTitle, selected);
  drawBattery(renderer, iconX, (kHeaderH - 11) / 2, ink, pct);
  text(renderer, font10(), iconX - 8 - bw, std::max(0, (kHeaderH - renderer.getLineHeight(font10())) / 2), bat,
       selected);
  drawTicks(renderer, kHeaderH, ink);
}

void drawHeader(GfxRenderer& renderer, Screen screen, bool selected) {
  drawHeaderTitle(renderer, screenLabel(screen), selected);
}

void drawTelemetry(GfxRenderer& renderer, int y, const char* line) {
  const auto p = palette();
  const int w = renderer.getScreenWidth();
  renderer.fillRect(0, y, w, kTeleH, p.paper);
  const int fh = renderer.getLineHeight(font10());
  char fit[96];
  fitText(renderer, font10(), line ? line : "", fit, sizeof(fit), w - 2 * kPad);
  text(renderer, font10(), kPad, y + std::max(0, (kTeleH - fh) / 2), fit);
  renderer.drawLine(0, y + kTeleH - 1, w - 1, y + kTeleH - 1, p.ink);
}

void drawTelemetry(GfxRenderer& renderer, int y, const char* line, const char* right) {
  if (!right || !right[0]) {
    drawTelemetry(renderer, y, line);
    return;
  }
  const auto p = palette();
  const int w = renderer.getScreenWidth();
  renderer.fillRect(0, y, w, kTeleH, p.paper);
  const int fh = renderer.getLineHeight(font10());
  const int ty = y + std::max(0, (kTeleH - fh) / 2);
  const int rw = renderer.getTextWidth(font10(), right);
  text(renderer, font10(), w - kPad - rw, ty, right);
  char fit[96];
  fitText(renderer, font10(), line ? line : "", fit, sizeof(fit), std::max(8, w - 3 * kPad - rw));
  text(renderer, font10(), kPad, ty, fit);
  renderer.drawLine(0, y + kTeleH - 1, w - 1, y + kTeleH - 1, p.ink);
}

void drawSectionRight(GfxRenderer& renderer, int y, const char* name, const char* rightLabel, int pad) {
  char label[48];
  std::snprintf(label, sizeof(label), "// %s", name ? name : "");
  const int fh = renderer.getLineHeight(font10());
  text(renderer, font10(), pad, y, label);
  const int lw = renderer.getTextWidth(font10(), label);
  const int w = renderer.getScreenWidth();
  int rightX = w - pad;
  if (rightLabel && rightLabel[0]) {
    const int rw = renderer.getTextWidth(font10(), rightLabel);
    rightX = w - pad - rw;
    text(renderer, font10(), rightX, y, rightLabel);
    rightX -= 10;
  }
  const int ruleY = y + fh / 2;
  // Hairline leader between section name and optional right label, no heap.
  for (int x = pad + lw + 8; x + 4 < rightX; x += 6) {
    renderer.drawLine(x, ruleY, x + 3, ruleY, palette().ink);
  }
}

void drawSection(GfxRenderer& renderer, int y, const char* name) { drawSectionRight(renderer, y, name, nullptr, kPad); }

void drawBracketFrame(GfxRenderer& renderer, int x, int y, int w, int h, bool ink, int arm) {
  if (arm < 4) arm = 4;
  if (arm > w / 2) arm = w / 2;
  if (arm > h / 2) arm = h / 2;
  renderer.drawLine(x, y, x + arm, y, ink);
  renderer.drawLine(x, y, x, y + arm, ink);
  renderer.drawLine(x + w - 1, y, x + w - 1 - arm, y, ink);
  renderer.drawLine(x + w - 1, y, x + w - 1, y + arm, ink);
  renderer.drawLine(x, y + h - 1, x + arm, y + h - 1, ink);
  renderer.drawLine(x, y + h - 1, x, y + h - 1 - arm, ink);
  renderer.drawLine(x + w - 1, y + h - 1, x + w - 1 - arm, y + h - 1, ink);
  renderer.drawLine(x + w - 1, y + h - 1, x + w - 1, y + h - 1 - arm, ink);
}

void drawSegmentedBar(GfxRenderer& renderer, int x, int y, int w, int h, int pct, bool ink) {
  if (w <= 0 || h <= 0) return;
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  constexpr int kSegs = 20;
  const int gap = 2;
  const int segW = std::max(2, (w - (kSegs - 1) * gap) / kSegs);
  const int filled = (pct * kSegs + 50) / 100;
  int cx = x;
  for (int i = 0; i < kSegs; ++i) {
    if (i < filled)
      renderer.fillRect(cx, y, segW, h, ink);
    else
      renderer.drawRect(cx, y, segW, h, ink);
    cx += segW + gap;
  }
}

void drawSquarePips(GfxRenderer& renderer, int cx, int y, int count, int selected, bool ink) {
  if (count <= 1) return;
  constexpr int kSize = 8;
  constexpr int kPitch = 16;
  const int total = count * kPitch - (kPitch - kSize);
  int x = cx - total / 2;
  for (int i = 0; i < count; ++i) {
    if (i == selected)
      renderer.fillRect(x, y, kSize, kSize, ink);
    else
      renderer.drawRect(x, y, kSize, kSize, ink);
    x += kPitch;
  }
}

int menuRowHeight() { return kRowH; }

void drawMenuRow(GfxRenderer& renderer, int y, int h, const MenuRow& row) {
  const auto p = palette();
  const int w = renderer.getScreenWidth();
  const bool sel = row.selected;
  renderer.fillRect(0, y, w, h, sel ? p.ink : p.paper);
  const bool ink = sel ? p.paper : p.ink;
  if (sel) {
    drawBracketFrame(renderer, 4, y + 2, w - 8, h - 4, ink, 10);
    renderer.drawText(font12(), 8, y + (h - renderer.getLineHeight(font12())) / 2, ">", ink);
  }
  int x = sel ? 22 : 12;
  if (row.number > 0) {
    char num[8];
    std::snprintf(num, sizeof(num), "%02d", row.number);
    renderer.drawText(font10(), x, y + (h - renderer.getLineHeight(font10())) / 2, num, ink);
    x += renderer.getTextWidth(font10(), "00") + 8;
  }
  drawIcon(renderer, x, y + (h - kIcon) / 2, row.icon, ink, kIcon);
  x += kIcon + 10;
  const int titleFont = font12();
  const int statusFont = font10();
  char status[32] = "";
  int statusW = 0;
  if (row.status && row.status[0]) {
    fitText(renderer, statusFont, row.status, status, sizeof(status), 140);
    statusW = renderer.getTextWidth(statusFont, status);
    renderer.drawText(statusFont, w - kPad - statusW, y + (h - renderer.getLineHeight(statusFont)) / 2, status, ink);
  }
  const int titleMax = std::max(8, w - kPad - statusW - 16 - x);
  char title[64];
  fitText(renderer, titleFont, row.title ? row.title : "", title, sizeof(title), titleMax);
  const int titleH = renderer.getLineHeight(titleFont);
  const int subH = row.subtitle && row.subtitle[0] ? renderer.getLineHeight(font10()) : 0;
  const int block = titleH + (subH ? subH + 2 : 0);
  int ty = y + std::max(0, (h - block) / 2);
  renderer.drawText(titleFont, x, ty, title, ink);
  if (subH) {
    char sub[64];
    fitText(renderer, font10(), row.subtitle, sub, sizeof(sub), titleMax);
    renderer.drawText(font10(), x, ty + titleH + 2, sub, ink);
  }
  // Dotted leader between title and status, vertically centered.
  if (statusW > 0) {
    const int titleW = renderer.getTextWidth(titleFont, title);
    const int ruleY = y + h / 2;
    for (int dx = x + titleW + 8; dx + 3 < w - kPad - statusW - 8; dx += 5) {
      renderer.drawPixel(dx, ruleY, ink);
    }
  }
}

// The header carries the battery, so the strip under it never repeats it: one battery level per page.
void formatStatusTelemetry(char* buf, size_t n, const char* detail) {
  if (!buf || n == 0) return;
  std::snprintf(buf, n, "%s", detail ? detail : "");
}

void formatGenericTelemetry(char* buf, size_t n, const char* title) {
  if (!buf || n == 0) return;
  buf[0] = '\0';
  if (!title || !title[0]) return;
  size_t o = std::snprintf(buf, n, "// ");
  for (const char* c = title; *c && o + 1 < n; ++c) {
    buf[o++] = (*c >= 'a' && *c <= 'z') ? static_cast<char>(*c - 'a' + 'A') : *c;
  }
  buf[o < n ? o : n - 1] = '\0';
}

void formatSettingsTelemetry(char* buf, size_t n) {
  const char* style = "AURELIUS DARK";
  if (SETTINGS.uiTheme == CrossPointSettings::AURELIUS &&
      SETTINGS.aureliusStyle == CrossPointSettings::AURELIUS_LIGHT) {
    style = "AURELIUS LIGHT";
  } else if (SETTINGS.uiTheme != CrossPointSettings::AURELIUS) {
    style = "THEME";
  }
  formatStatusTelemetry(buf, n, style);
}

void formatLibraryTelemetry(GfxRenderer& renderer, char* buf, size_t n) {
  const int maxW = std::max(8, renderer.getScreenWidth() - 2 * kPad);
  HomeTelemetry::formatLibrary(buf, n, bookCount(), finishedCount(), maxW,
                               [&](const char* cand) { return renderer.getTextWidth(font10(), cand); });
}

void formatLibraryTelemetry(char* buf, size_t n) {
  HomeTelemetry::formatLibrary(buf, n, bookCount(), finishedCount(), 0, [](const char*) { return 0; });
}

void formatGoalsTelemetry(char* buf, size_t n) {
  const int goals = goalCount();
  char detail[24] = "";
  if (goals > 0) std::snprintf(detail, sizeof(detail), "%d GOAL%s", goals, goals == 1 ? "" : "S");
  formatStatusTelemetry(buf, n, detail[0] ? detail : "NO GOALS");
}

void noteBookCount(int n) { sNotedBooks = n < 0 ? 0 : n; }

void noteLibraryStats(int books, int finished) {
  sNotedBooks = books < 0 ? 0 : books;
  sNotedFinished = finished < 0 ? 0 : finished;
}

namespace {
int currentHomeStreak() {
  uint32_t today = 0;
  if (!READING_LOG.currentYmd(today)) return 0;
  const auto& days = READING_LOG.getDays();
  return ReadingCalendar::readingStreak(today, days.data(), static_cast<int>(days.size()));
}
}  // namespace

void formatHomeTelemetry(GfxRenderer& renderer, char* buf, size_t n) {
  const int maxW = std::max(8, renderer.getScreenWidth() - 2 * kPad);
  HomeTelemetry::formatHome(buf, n, bookCount(), finishedCount(), currentHomeStreak(), maxW,
                            [&](const char* cand) { return renderer.getTextWidth(font10(), cand); });
}

void formatHomeTelemetry(char* buf, size_t n) {
  HomeTelemetry::formatHome(buf, n, bookCount(), finishedCount(), currentHomeStreak(), 0,
                            [](const char*) { return 0; });
}

void formatDeviceTelemetry(char* buf, size_t n) {
  char ver[24];
  shortVersion(ver, sizeof(ver));
  const int books = bookCount();
  const int goals = goalCount();
  char booksPart[24] = "";
  char goalsPart[24] = "";
  if (books > 0) std::snprintf(booksPart, sizeof(booksPart), "%d BOOK%s", books, books == 1 ? "" : "S");
  if (goals > 0)
    std::snprintf(goalsPart, sizeof(goalsPart), "%s%d GOAL%s", books > 0 ? "  //  " : "", goals, goals == 1 ? "" : "S");
  // Firmware version lives on the 6th tile; keep this strip from clipping.
  if (goalsPart[0] || booksPart[0])
    std::snprintf(buf, n, "%s%s", booksPart, goalsPart);
  else
    std::snprintf(buf, n, "FW %s", ver);
}

int deviceTileCount() { return 6; }
int deviceSelectable() { return 5; }

void tileGrid(GfxRenderer& renderer, int& tilesTop, int& tileW, int& tileH) {
  tilesTop = chromeTop(true) + 36;
  const int w = renderer.getScreenWidth();
  const int h = renderer.getScreenHeight();
  tileW = (w - 2 * kPad - kTileGap) / 2;
  const int avail = h - tilesTop - kPad;
  tileH = (avail - 2 * kTileGap) / 3;
}

void deviceTileRect(GfxRenderer& renderer, int index, int& x, int& y, int& w, int& h) {
  int top, tw, th;
  tileGrid(renderer, top, tw, th);
  if (index < 0) index = 0;
  if (index > 5) index = 5;
  const int col = index % 2;
  const int row = index / 2;
  x = kPad + col * (tw + kTileGap);
  y = top + row * (th + kTileGap);
  w = tw;
  h = th;
}

void paintOneTile(GfxRenderer& renderer, int index, int selected, bool opdsServers) {
  const auto p = palette();
  int x, y, w, h;
  deviceTileRect(renderer, index, x, y, w, h);
  const bool sel = (index == selected) && index < deviceSelectable();
  renderer.fillRect(x, y, w, h, sel ? p.ink : p.paper);
  renderer.drawRect(x, y, w, h, sel ? p.paper : p.ink);
  if (sel) drawBracketFrame(renderer, x + 3, y + 3, w - 6, h - 6, sel ? p.paper : p.ink, 14);
  const bool ink = sel ? p.paper : p.ink;

  if (index == 5) {
    const int mark = std::min(w, h) / 3;
    const int midY = y + h / 2 - 8;
    drawMark(renderer, x + w / 2, midY, mark, ink);
    const char* name = "AURELIUS";
    const int nw = renderer.getTextWidth(font12(), name);
    const int ny = midY + mark / 2 + 6;
    renderer.drawText(font12(), x + (w - nw) / 2, ny, name, ink);
    char ver[24];
    shortVersion(ver, sizeof(ver));
    char line[40];
    std::snprintf(line, sizeof(line), "// %s", ver);
    const int lw = renderer.getTextWidth(font10(), line);
    renderer.drawText(font10(), x + (w - lw) / 2, ny + renderer.getLineHeight(font12()) + 2, line, ink);
    return;
  }

  Icon icon = Icon::Mark;
  const char* title = "";
  const char* subtitle = "";
  char status[24] = "";
  if (index == 0) {
    icon = Icon::Folder;
    title = "FILES";
    subtitle = "BROWSE";
  } else if (index == 1) {
    icon = Icon::Flag;
    title = "GOALS";
    subtitle = "HABITS";
    const int n = goalCount();
    if (n > 0) std::snprintf(status, sizeof(status), "%d ACTIVE", n);
  } else if (index == 2) {
    icon = opdsServers ? Icon::Catalog : Icon::Book;
    title = opdsServers ? "CATALOG" : "LIBRARY";
    subtitle = opdsServers ? "SERVERS" : "SHELF";
    const int n = bookCount();
    if (n > 0) std::snprintf(status, sizeof(status), "%d BOOK%s", n, n == 1 ? "" : "S");
  } else if (index == 3) {
    icon = Icon::Transfer;
    title = "TRANSFER";
    subtitle = "LINKS";
    std::snprintf(status, sizeof(status), "WIFI %s", wifiUp() ? "ON" : "OFF");
  } else if (index == 4) {
    icon = Icon::Settings;
    title = "SETTINGS";
    subtitle = "CONFIG";
    std::snprintf(status, sizeof(status), "%s", darkStyle() ? "DARK" : "LIGHT");
  }

  char num[8];
  std::snprintf(num, sizeof(num), "%02d", index + 1);
  const int headerY = y + 6;
  renderer.drawText(font10(), x + 8, headerY, num, ink);
  if (status[0]) {
    const int sw = renderer.getTextWidth(font10(), status);
    renderer.drawText(font10(), x + w - 8 - sw, headerY, status, ink);
  }
  const int titleH = renderer.getLineHeight(font12());
  const int subH = renderer.getLineHeight(font10());
  const int titleY = y + h - 10 - subH - titleH;
  const int iconSize = 28;
  const int iconTop = headerY + renderer.getLineHeight(font10()) + 4;
  const int iconBot = titleY - 4;
  const int iconY = iconTop + std::max(0, (iconBot - iconTop - iconSize) / 2);
  drawIcon(renderer, x + (w - iconSize) / 2, iconY, icon, ink, iconSize);
  const int titleW = renderer.getTextWidth(font12(), title);
  renderer.drawText(font12(), x + (w - titleW) / 2, titleY, title, ink);
  if (subtitle && subtitle[0]) {
    const int sw = renderer.getTextWidth(font10(), subtitle);
    renderer.drawText(font10(), x + (w - sw) / 2, titleY + titleH + 1, subtitle, ink);
  }
  if (sel) renderer.drawText(font12(), x + 8, iconY, ">", ink);
}

void drawDeviceTiles(GfxRenderer& renderer, int selected, bool opdsServers) {
  if (selected < 0) selected = 0;
  if (selected >= deviceSelectable()) selected = deviceSelectable() - 1;
  fillPaper(renderer);
  drawHeader(renderer, Screen::Device);
  char tele[96];
  formatDeviceTelemetry(tele, sizeof(tele));
  drawTelemetry(renderer, kHeaderH + kTickH, tele);
  drawSection(renderer, chromeTop(true) + 8, "SYSTEM");
  for (int i = 0; i < deviceTileCount(); ++i) paintOneTile(renderer, i, selected, opdsServers);
}

bool deviceTileAt(GfxRenderer& renderer, int px, int py, int& index) {
  for (int i = 0; i < deviceSelectable(); ++i) {
    int x, y, w, h;
    deviceTileRect(renderer, i, x, y, w, h);
    if (px >= x && px < x + w && py >= y && py < y + h) {
      index = i;
      return true;
    }
  }
  return false;
}

void moveDeviceTile(int& selected, int dx, int dy) {
  if (selected < 0) selected = 0;
  if (selected >= deviceSelectable()) selected = deviceSelectable() - 1;
  int col = (selected == 4) ? 0 : (selected % 2);
  int row = (selected == 4) ? 2 : (selected / 2);
  col += dx;
  row += dy;
  if (col < 0) col = 0;
  if (col > 1) col = 1;
  if (row < 0) row = 0;
  if (row > 2) row = 2;
  if (row == 2)
    selected = 4;
  else
    selected = row * 2 + col;
}

void paintDeviceTileMove(GfxRenderer& renderer, int from, int to, bool opdsServers) {
  if (from == to) return;
  paintOneTile(renderer, from, to, opdsServers);
  paintOneTile(renderer, to, to, opdsServers);
}

void drawRecord(GfxRenderer& renderer, int y, int x, int w, const char* title, const char* author, int percent,
                bool started, const char* chapterLine, const char* leftLine, const char* accessLine, int index,
                int count) {
  const auto p = palette();
  drawSection(renderer, y, "RECORD");
  if (count > 0) {
    char idx[16];
    std::snprintf(idx, sizeof(idx), "%02d / %02d", index + 1, count);
    const int iw = renderer.getTextWidth(font10(), idx);
    const auto pal = palette();
    renderer.fillRect(x + w - iw - 4, y, iw + 4, renderer.getLineHeight(font10()), pal.paper);
    text(renderer, font10(), x + w - iw, y, idx);
  }
  const int labH = renderer.getLineHeight(font10());
  const int rowH = labH + 4;
  int ty = y + labH + 6;
  const int labW = renderer.getTextWidth(font10(), "REMAINING");
  const int valX = x + labW + 12;
  const int valW = std::max(8, w - (valX - x));

  auto field = [&](const char* lab, const char* val) {
    if (val == nullptr || val[0] == '\0') return;
    text(renderer, font10(), x, ty, lab);
    char buf[80];
    fitText(renderer, font10(), val, buf, sizeof(buf), valW);
    text(renderer, font10(), valX, ty, buf);
    ty += rowH;
  };

  if (title && title[0])
    field("TITLE", title);
  else
    ty += rowH;
  if (author && author[0])
    field("AUTHOR", author);
  else
    ty += rowH;

  text(renderer, font10(), x, ty, "PROGRESS");
  if (!started) {
    text(renderer, font10(), valX, ty, "NOT STARTED");
  } else {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    char pct[8];
    std::snprintf(pct, sizeof(pct), "%d%%", percent);
    const int pw = renderer.getTextWidth(font10(), pct);
    text(renderer, font10(), valX, ty, pct);
    const int barX = valX + pw + 8;
    const int barW = std::max(8, x + w - barX);
    drawSegmentedBar(renderer, barX, ty + 2, barW, std::max(6, labH - 4), percent, p.ink);
  }
  ty += rowH;
  field("CHAPTER", chapterLine);
  if (started)
    field("REMAINING", leftLine);
  else
    ty += rowH;
  field("ACCESS", accessLine);
}

int recordHeight(GfxRenderer& renderer) {
  const int labH = std::max(1, renderer.getLineHeight(font10()));
  const int rowH = labH + 4;
  // Section plus TITLE, AUTHOR, PROGRESS, CHAPTER, REMAINING. ACCESS is
  // omitted unless a real timestamp exists, and is not reserved, so the
  // hero does not jump for a field we usually cannot fill.
  return labH + 6 + 5 * rowH;
}

void drawHeroMat(GfxRenderer& renderer, int x, int y, int w, int h, bool selected) {
  const auto p = palette();
  constexpr int mat = 6;
  if (w <= 2 * mat + 8 || h <= 2 * mat + 8) return;
  // Ink frame around the inset cover (white on Dark, black on Light).
  renderer.drawRect(x, y, w, h, mat, p.ink);
  const int bx = x - 3;
  const int by = y - 3;
  const int bw = w + 6;
  const int bh = h + 6;
  drawBracketFrame(renderer, bx, by, bw, bh, p.ink, selected ? 18 : 14);
}

void drawSplash(GfxRenderer& renderer, const char* version) {
  fillPaper(renderer);
  const int w = renderer.getScreenWidth();
  const int h = renderer.getScreenHeight();
  const auto p = palette();
  drawMark(renderer, w / 2, h / 2 - 48, 200, p.ink);
  const char* name = "AURELIUS";
  const int nw = renderer.getTextWidth(font16(), name);
  const int nameY = h / 2 + 80;
  text(renderer, font16(), (w - nw) / 2, nameY, name);
  const char* sub = "READ  //  RECORD";
  const int sw = renderer.getTextWidth(font10(), sub);
  text(renderer, font10(), (w - sw) / 2, nameY + renderer.getLineHeight(font16()) + 8, sub);
  if (version && version[0]) {
    char ver[32];
    shortVersion(ver, sizeof(ver));
    const int vw = renderer.getTextWidth(font10(), ver);
    text(renderer, font10(), (w - vw) / 2, h - 36, ver);
  }
}

namespace {

uint32_t sleepReadLe32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

std::string sleepBasenameStem(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1);
  const size_t dot = name.find_last_of('.');
  if (dot != std::string::npos && dot > 0) name.resize(dot);
  return name;
}

struct SleepCardData {
  bool hasBook = false;
  std::string title;
  std::string author;
  int chapterNumber = 0;
  bool finished = false;
  std::string chapterTitle;
  int percent = 0;
  int page = 0;
  int pages = 0;
  int streakDays = 0;
  uint32_t todayPages = 0;
  bool hasGoal = false;
  bool goalFinished = false;
  bool goalHasEstimate = false;
  uint32_t goalRemainingToday = 0;
  uint32_t goalTotalPagesLeft = 0;
};

SleepCardData gatherSleepCardData() {
  SleepCardData d;

  uint32_t today = 0;
  if (ReadingHeatmap::localToday(today)) {
    const auto& days = READING_LOG.getDays();
    d.streakDays = ReadingCalendar::readingStreak(today, days.data(), static_cast<int>(days.size()));
    d.todayPages = READING_LOG.pagesOn(today);
  }

  const std::string& path = APP_STATE.openEpubPath;
  if (path.empty() || !Storage.exists(path.c_str())) {
    return d;
  }

  d.hasBook = true;
  for (const auto& rec : RECENT_BOOKS.getBooks()) {
    if (rec.path == path) {
      d.title = rec.title;
      d.author = rec.author;
      d.percent = std::clamp(rec.progressPercent, 0, 100);
      break;
    }
  }

  uint8_t data[10]{};
  if (FsHelpers::hasEpubExtension(path)) {
    if (auto epub = makeUniqueNoThrow<Epub>(path, "/.crosspoint")) {
      if (epub->load(false, true)) {
        if (d.title.empty()) d.title = epub->getTitle();
        if (d.author.empty()) d.author = epub->getAuthor();
        const int size = ProgressFile::read("SLP", epub->getCachePath(), data, sizeof(data), false);
        if (size == 4 || size == 6 || size == 10) {
          const int spine = data[0] | (data[1] << 8);
          const int page = data[2] | (data[3] << 8);
          const int total = size >= 6 ? (data[4] | (data[5] << 8)) : 0;
          const int spineCount = epub->getSpineItemsCount();
          const size_t bookSize = epub->getBookSize();
          if (spineCount > 0 && bookSize > 0 && spine <= spineCount) {
            if (spine == spineCount) {
              d.percent = 100;
              d.finished = true;
            } else {
              const int tocIdx = epub->getTocIndexForSpineIndex(spine);
              if (tocIdx >= 0) {
                d.chapterNumber = tocIdx + 1;
                d.chapterTitle = epub->getTocItem(tocIdx).title;
              } else {
                d.chapterNumber = spine + 1;
              }
              if (!d.chapterTitle.empty() && d.chapterTitle == d.title) {
                d.chapterTitle.clear();
              }
              const bool pageKnown = total > 0 && page != UINT16_MAX;
              const float fraction = pageKnown ? std::clamp(float(page) / total, 0.0f, 1.0f) : 0.0f;
              const float progress = std::clamp(epub->calculateProgress(spine, fraction), 0.0f, 1.0f);
              d.percent = static_cast<int>(progress * 100 + 0.5f);
              if (pageKnown) {
                const int chapPage = std::min(page, total - 1) + 1;
                const size_t before = spine >= 1 ? epub->getCumulativeSpineItemSize(spine - 1) : 0;
                const size_t chapterBytes = epub->getCumulativeSpineItemSize(spine) - before;
                const float share = static_cast<float>(chapterBytes) / static_cast<float>(bookSize);
                if (share > 0.0001f) {
                  const int estTotal = std::max(1, static_cast<int>(static_cast<float>(total) / share + 0.5f));
                  const float read = epub->calculateProgress(spine, static_cast<float>(chapPage) / total);
                  const int estPage = std::clamp(static_cast<int>(read * estTotal + 0.5f), 1, estTotal);
                  d.page = estPage;
                  d.pages = estTotal;
                } else {
                  d.page = chapPage;
                  d.pages = total;
                }
              }
            }
          }
        }
      }
    }
  } else if (FsHelpers::hasXtcExtension(path)) {
    if (auto xtc = makeUniqueNoThrow<Xtc>(path, "/.crosspoint")) {
      if (xtc->load()) {
        if (d.title.empty()) d.title = xtc->getTitle();
        if (d.author.empty()) d.author = xtc->getAuthor();
        if (ProgressFile::read("SLP", xtc->getCachePath(), data, 4, false) == 4) {
          const uint32_t page = sleepReadLe32(data);
          const uint32_t pages = xtc->getPageCount();
          if (pages > 0) {
            d.percent = page >= pages ? 100 : xtc->calculateProgress(page);
            d.page = static_cast<int>(std::min(page, pages - 1) + 1);
            d.pages = static_cast<int>(pages);
            d.finished = (page >= pages);
          }
        }
        if (xtc->hasChapters() && d.page > 0) {
          const auto& chaps = xtc->getChapters();
          for (size_t i = 0; i < chaps.size(); ++i) {
            if (static_cast<uint32_t>(d.page) >= chaps[i].startPage &&
                static_cast<uint32_t>(d.page) <= chaps[i].endPage) {
              d.chapterNumber = static_cast<int>(i + 1);
              d.chapterTitle = chaps[i].name;
              break;
            }
          }
        }
      }
    }
  } else if (FsHelpers::hasTxtExtension(path) || FsHelpers::hasMarkdownExtension(path)) {
    Txt txt(path, "/.crosspoint");
    if (ProgressFile::read("SLP", txt.getCachePath(), data, 4, false) == 4) {
      const uint32_t page = data[0] | (data[1] << 8);
      HalFile index;
      uint8_t header[30];
      if (Storage.openFileForRead("SLP", txt.getCachePath() + "/index.bin", index) &&
          index.read(header, sizeof(header)) == sizeof(header)) {
        if (sleepReadLe32(header) == 0x54585449 && header[4] == 3) {
          const uint32_t pages = sleepReadLe32(header + 26);
          HalFile source;
          if (pages > 0 && pages <= (index.size() - sizeof(header)) / 4 &&
              Storage.openFileForRead("SLP", path, source) && source.size() == sleepReadLe32(header + 5)) {
            d.percent = std::min<int>(100, static_cast<int>((page + 1) * 100ULL / pages));
            d.page = static_cast<int>(std::min(page, pages - 1) + 1);
            d.pages = static_cast<int>(pages);
            d.finished = (page >= pages);
          }
        }
      }
    }
  }

  if (d.title.empty()) d.title = sleepBasenameStem(path);

  if (const ReadingGoal* goal = READING_LOG.goalFor(path.c_str())) {
    d.hasGoal = true;
    d.goalFinished = d.finished || d.percent >= 100 || goal->lastPercent >= 0.995f;
    if (today != 0) {
      const auto pace = READING_LOG.paceOf(*goal, today);
      d.goalHasEstimate = pace.hasEstimate && pace.need > 0;
      d.goalRemainingToday = pace.remaining;
      d.goalTotalPagesLeft = goal->lastPagesLeft;
    }
  }

  return d;
}

}  // namespace

void drawSleepScreen(GfxRenderer& renderer) {
  renderer.clearScreen(clearByte());
  AureliusPerf::setScreen("sleep");

  const int w = renderer.getScreenWidth();
  const int h = renderer.getScreenHeight();
  const auto p = palette();

  drawHeader(renderer, Screen::Sleep);

  const SleepCardData card = gatherSleepCardData();

  const auto& fonts = renderer.getFontMap();
  const int titleFont = fonts.count(NOTOSERIF_18_FONT_ID) ? NOTOSERIF_18_FONT_ID : NOTOSERIF_14_FONT_ID;
  const int authorFont = NOTOSERIF_14_FONT_ID;
  const int chapterFont = NOTOSERIF_14_FONT_ID;

  const int cardInnerW = std::max(100, w - 40 - 56);
  std::vector<std::string> titleLines;
  std::string subtitle;
  if (card.hasBook) {
    titleLines = renderer.wrappedText(titleFont, card.title.c_str(), cardInnerW, 2, EpdFontFamily::BOLD);
    if (!card.author.empty()) {
      subtitle = renderer.truncatedText(authorFont, card.author.c_str(), cardInnerW, EpdFontFamily::REGULAR);
    }
  } else {
    titleLines.emplace_back("Aurelius");
    subtitle = "No book currently open";
  }

  std::string chapKicker;
  std::string chapTitle;
  if (card.hasBook) {
    if (card.finished) {
      chapKicker = "FINISHED";
    } else if (card.chapterNumber > 0) {
      char kbuf[24];
      std::snprintf(kbuf, sizeof(kbuf), "CHAPTER %d", card.chapterNumber);
      chapKicker = kbuf;
    }
    if (!card.chapterTitle.empty()) {
      auto eqNoCase = [](const std::string& a, const std::string& b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i) {
          if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
        }
        return true;
      };
      if (chapKicker.empty() || !eqNoCase(card.chapterTitle, chapKicker)) {
        chapTitle = renderer.truncatedText(chapterFont, card.chapterTitle.c_str(), cardInnerW, EpdFontFamily::BOLD);
      }
    }
  }

  SleepExLibrisLayout::Input in;
  in.screenW = w;
  in.screenH = h;
  in.headerH = kHeaderH;
  in.footerH = 46;
  in.sealR = 36;
  in.kickerH = renderer.getLineHeight(font10());
  in.titleH = renderer.getLineHeight(titleFont);
  in.titleLines = static_cast<int>(titleLines.size());
  in.authorH = renderer.getLineHeight(authorFont);
  in.hasAuthor = !subtitle.empty();
  in.chapterKickerH = renderer.getLineHeight(font10());
  in.hasChapterKicker = !chapKicker.empty();
  in.chapterTitleH = renderer.getLineHeight(chapterFont);
  in.hasChapterTitle = !chapTitle.empty();
  in.hasBook = card.hasBook;
  in.pctH = renderer.getLineHeight(font16());
  in.barH = 22;
  in.statRowH = renderer.getLineHeight(font10());
  in.statsCount = card.hasGoal ? 3 : 2;

  const auto plan = SleepExLibrisLayout::computePlan(in);
  if (!plan.valid) return;

  renderer.drawRect(plan.cardX, plan.cardY, plan.cardW, plan.cardH, p.ink);

  // Ex Libris circular seal with centered "A"
  {
    LAYOUT_PROBE_IMAGE(renderer, plan.sealCx - plan.sealR, plan.sealCy - plan.sealR, 2 * plan.sealR + 1,
                       2 * plan.sealR + 1);
    circle(renderer, plan.sealCx, plan.sealCy, plan.sealR, p.ink);
    circle(renderer, plan.sealCx, plan.sealCy, plan.sealR - 1, p.ink);
  }
  const int aW = renderer.getTextWidth(font16(), "A");
  const int aH = renderer.getLineHeight(font16());
  text(renderer, font16(), plan.sealCx - aW / 2, plan.sealCy - aH / 2, "A");

  const char* kicker = card.hasBook ? "// CONTINUE READING" : "// EX LIBRIS";
  const int kw = renderer.getTextWidth(font10(), kicker);
  text(renderer, font10(), (w - kw) / 2, plan.kickerY, kicker);

  if (plan.titleLines >= 1 && !titleLines.empty()) {
    const int tw0 = renderer.getTextWidth(titleFont, titleLines[0].c_str(), EpdFontFamily::BOLD);
    renderer.drawText(titleFont, (w - tw0) / 2, plan.titleY0, titleLines[0].c_str(), p.ink, EpdFontFamily::BOLD);
  }
  if (plan.titleLines >= 2 && titleLines.size() >= 2) {
    const int tw1 = renderer.getTextWidth(titleFont, titleLines[1].c_str(), EpdFontFamily::BOLD);
    renderer.drawText(titleFont, (w - tw1) / 2, plan.titleY1, titleLines[1].c_str(), p.ink, EpdFontFamily::BOLD);
  }

  if (plan.hasAuthor) {
    const int aw = renderer.getTextWidth(authorFont, subtitle.c_str(), EpdFontFamily::REGULAR);
    renderer.drawText(authorFont, (w - aw) / 2, plan.authorY, subtitle.c_str(), p.ink, EpdFontFamily::REGULAR);
  }

  if (plan.hasBook) {
    renderer.drawLine(plan.innerX, plan.div1Y, plan.innerX + plan.innerW - 1, plan.div1Y, p.ink);

    if (plan.hasChapterKicker) {
      const int ckw = renderer.getTextWidth(font10(), chapKicker.c_str());
      text(renderer, font10(), (w - ckw) / 2, plan.chapterKickerY, chapKicker.c_str());
    }
    if (plan.hasChapterTitle) {
      const int ctw = renderer.getTextWidth(chapterFont, chapTitle.c_str(), EpdFontFamily::BOLD);
      renderer.drawText(chapterFont, (w - ctw) / 2, plan.chapterTitleY, chapTitle.c_str(), p.ink, EpdFontFamily::BOLD);
    }

    char pctBuf[12];
    std::snprintf(pctBuf, sizeof(pctBuf), "%d%%", std::clamp(card.percent, 0, 100));
    text(renderer, font16(), plan.innerX, plan.pctY, pctBuf);

    char pagesBuf[32];
    SleepExLibrisLayout::formatPages(card.page, card.pages, pagesBuf, sizeof(pagesBuf));
    if (pagesBuf[0]) {
      const int pw = renderer.getTextWidth(font10(), pagesBuf);
      text(renderer, font10(), plan.innerX + plan.innerW - pw, plan.pagesY, pagesBuf);
    }

    renderer.drawRect(plan.innerX, plan.barBoxY, plan.innerW, plan.barBoxH, p.ink);
    drawSegmentedBar(renderer, plan.innerX + 3, plan.barBoxY + 3, plan.innerW - 6, plan.barBoxH - 6, card.percent,
                     p.ink);
  }

  renderer.drawLine(plan.innerX, plan.div2Y, plan.innerX + plan.innerW - 1, plan.div2Y, p.ink);

  auto drawStatRow = [&](int rowIdx, const char* label, const char* value) {
    if (rowIdx >= plan.statsCount) return;
    const int ry = plan.statsY[rowIdx];
    text(renderer, font10(), plan.innerX, ry, label);
    const int lw = renderer.getTextWidth(font10(), label);
    char fitted[48];
    fitText(renderer, font10(), value, fitted, sizeof(fitted), std::max(24, plan.innerW - lw - 16));
    const int vw = renderer.getTextWidth(font10(), fitted);
    text(renderer, font10(), plan.innerX + plan.innerW - vw, ry, fitted);
  };

  char streakBuf[32];
  SleepExLibrisLayout::formatStreak(card.streakDays, streakBuf, sizeof(streakBuf));
  drawStatRow(0, "STREAK", streakBuf);

  char todayBuf[32];
  SleepExLibrisLayout::formatToday(card.todayPages, todayBuf, sizeof(todayBuf));
  drawStatRow(1, "TODAY", todayBuf);

  if (card.hasGoal) {
    char goalBuf[40];
    SleepExLibrisLayout::formatGoal(card.goalFinished, card.goalHasEstimate, card.goalRemainingToday,
                                    card.goalTotalPagesLeft, goalBuf, sizeof(goalBuf));
    drawStatRow(2, "GOAL", goalBuf);
  }

  renderer.drawLine(0, plan.footerRuleY, w - 1, plan.footerRuleY, p.ink);
  char foot[48];
  fitText(renderer, font10(), "ASLEEP  //  PRESS POWER TO WAKE", foot, sizeof(foot), w - 2 * kPad);
  const int fw = renderer.getTextWidth(font10(), foot);
  text(renderer, font10(), (w - fw) / 2, plan.footerTextY, foot);
}

void drawReaderHeadBand(GfxRenderer& renderer, int chapterNumber, const char* bookTitle, bool night,
                        const char* chapterTitle) {
  const AureliusPalette pal = readerPalette(night);
  const int w = renderer.getScreenWidth();
  const int band = kHeaderH + kTickH;
  renderer.fillRect(0, 0, w, band, pal.paper);
  const bool ink = pal.ink;
  drawMark(renderer, 18, kHeaderH / 2, 21, ink);
  // The left kicker is the chapter's own TOC title ("THE LAST OF THE BENNETS"),
  // falling back to CHAPTER N when the book has no usable title for it: none,
  // the same as the book title, or a script the HUD font cannot draw.
  char left[96];
  const bool titled =
      chapterTitle && chapterTitle[0] && !(bookTitle && bookTitle[0] && std::strcmp(chapterTitle, bookTitle) == 0) &&
      ChapterKicker::normalize(chapterTitle, left, sizeof(left)) > 0 && fontCovers(renderer, font12(), left);
  if (!titled) {
    if (chapterNumber > 0)
      std::snprintf(left, sizeof(left), "CHAPTER %d", chapterNumber);
    else
      std::snprintf(left, sizeof(left), "CHAPTER");
  }
  const int fh = renderer.getLineHeight(font12());
  const int textY = std::max(0, (kHeaderH - fh) / 2);
  constexpr int kLeftX = 34;
  // Keep a clear gap after the kicker so the book title reads as a right-hand
  // label, not as a continuation of the chapter.
  constexpr int kGap = 20;
  const int avail = w - 16 - kLeftX;
  const int leftW = renderer.getTextWidth(font12(), left);
  const int bookW = bookTitle && bookTitle[0] ? renderer.getTextWidth(font12(), bookTitle) : 0;
  const auto share = ChapterKicker::split(avail, leftW, bookW, kGap, 180, w / 2);
  char shown[96];
  fitText(renderer, font12(), left, shown, sizeof(shown), share.leftMax);
  renderer.drawText(font12(), kLeftX, textY, shown, ink);
  if (share.bookMax > 0) {
    char title[64];
    fitText(renderer, font12(), bookTitle, title, sizeof(title), share.bookMax);
    const int tw = renderer.getTextWidth(font12(), title);
    renderer.drawText(font12(), w - 16 - tw, textY, title, ink);
  }
  drawTicks(renderer, kHeaderH, ink);
}

int readerFootCenterRoom(GfxRenderer& renderer, const bool showBattery, const bool showBatteryPercent,
                         const char* percent) {
  const int w = renderer.getScreenWidth();
  const int font = font10();
  int leftEnd = 0;
  if (showBattery) {
    leftEnd = kPad + 24;  // battery icon, nub included
    if (showBatteryPercent) {
      char bat[8];
      std::snprintf(bat, sizeof(bat), "%d%%", batteryPct());
      leftEnd = kPad + 26 + renderer.getTextWidth(font, bat);
    }
  }
  const int rightStart = (percent && percent[0]) ? w - kPad - renderer.getTextWidth(font, percent) : w;
  return ReaderReadout::centerRoom(w, leftEnd, rightStart, 8);
}

void drawReaderFootBand(GfxRenderer& renderer, int bandTop, int bandBottom, int ruleY, int baseline, bool showBattery,
                        bool showBatteryPercent, const char* chapterPage, const char* percent, int progress,
                        int barHeight, bool night) {
  if (bandBottom <= bandTop) return;
  const AureliusPalette pal = readerPalette(night);
  const int w = renderer.getScreenWidth();
  renderer.fillRect(0, bandTop, w, bandBottom - bandTop, pal.paper);
  const bool ink = pal.ink;
  const int ticksY = bandTop;
  drawTicks(renderer, ticksY, ink);
  const int font = font10();
  const int fh = renderer.getLineHeight(font);
  int textY = ticksY + tickHeight() + 4;
  if (textY + fh > bandBottom) textY = bandBottom - fh;
  (void)ruleY;
  (void)baseline;
  if (showBattery) {
    drawBattery(renderer, kPad, textY + std::max(0, (fh - 11) / 2), ink, batteryPct());
    if (showBatteryPercent) {
      char bat[8];
      std::snprintf(bat, sizeof(bat), "%d%%", batteryPct());
      renderer.drawText(font, kPad + 26, textY, bat, ink);
    }
  }
  if (chapterPage && chapterPage[0]) {
    const int cw = renderer.getTextWidth(font, chapterPage);
    renderer.drawText(font, (w - cw) / 2, textY, chapterPage, ink);
  }
  if (percent && percent[0]) {
    const int pw = renderer.getTextWidth(font, percent);
    renderer.drawText(font, w - kPad - pw, textY, percent, ink);
  }
  if (barHeight > 0) {
    const int bh = std::max(4, barHeight);
    int by = bandBottom - bh - 4;
    if (by < textY + fh + 2) by = textY + fh + 2;
    if (by + bh <= bandBottom) {
      int pct = progress;
      if (pct < 0) pct = 0;
      if (pct > 100) pct = 100;
      drawSegmentedBar(renderer, kPad, by, w - 2 * kPad, bh, pct, ink);
    }
  }
}

int tabHeight() { return 48; }

void drawTabStrip(GfxRenderer& renderer, int y, const char* const* labels, int count, int selected, int caret) {
  if (labels == nullptr || count <= 0) return;
  const auto p = palette();
  const int w = renderer.getScreenWidth();
  const int h = tabHeight();
  const int font = font12();
  const int fontH = std::max(1, renderer.getLineHeight(font));
  const int textY = y + std::max(0, (h - fontH) / 2);
  renderer.fillRect(0, y, w, h, p.paper);
  const int slot = w / count;
  for (int i = 0; i < count; ++i) {
    const int x = i * slot;
    const int tw = (i == count - 1) ? w - x : slot;
    const bool on = i == selected;
    if (on)
      renderer.fillRect(x, y, tw, h, p.ink);
    else
      renderer.drawRect(x, y, tw, h, p.ink);
    const char* label = labels[i] ? labels[i] : "";
    const int labelW = renderer.getTextWidth(font, label);
    const int caretW = (on && (caret == 0 || caret == 1)) ? 12 : 0;
    const int labelX = x + std::max(4, (tw - labelW - caretW) / 2);
    text(renderer, font, labelX, textY, label, on);
    if (caretW) {
      const bool ink = on ? p.paper : p.ink;
      const int cx = labelX + labelW + 7;
      const int cy = textY + fontH / 2;
      // Filled 7x5 triangle: down for descending, up for ascending.
      if (caret == 1) {
        for (int dy = 0; dy < 5; ++dy) {
          const int half = dy;
          renderer.drawLine(cx - half, cy - 2 + dy, cx + half, cy - 2 + dy, ink);
        }
      } else {
        for (int dy = 0; dy < 5; ++dy) {
          const int half = 4 - dy;
          renderer.drawLine(cx - half, cy - 2 + dy, cx + half, cy - 2 + dy, ink);
        }
      }
    }
  }
}

void paintSpicyRows(GfxRenderer& renderer, int y, const MenuRow* rows, int count) {
  if (rows == nullptr || count <= 0) return;
  const int h = menuRowHeight();
  const auto p = palette();
  const int w = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();
  if (y < sh) renderer.fillRect(0, y, w, sh - y, p.paper);
  for (int i = 0; i < count; ++i) {
    if (y + (i + 1) * h > sh) break;
    drawMenuRow(renderer, y + i * h, h, rows[i]);
  }
}

int listTop() { return chromeTop(true) + 32; }

int contentTop(int fallback) { return active() ? listTop() : fallback; }

int listRowHeight() { return menuRowHeight(); }

HalDisplay::RefreshMode firstFrameRefresh() { return HalDisplay::HALF_REFRESH; }

HalDisplay::RefreshMode moveRefresh() { return HalDisplay::FAST_REFRESH; }

const char* refreshName(HalDisplay::RefreshMode mode) {
  switch (mode) {
    case HalDisplay::FULL_REFRESH:
      return "FULL";
    case HalDisplay::HALF_REFRESH:
      return "HALF";
    case HalDisplay::FAST_REFRESH:
      return "FAST";
  }
  return "?";
}

}  // namespace AureliusHud
