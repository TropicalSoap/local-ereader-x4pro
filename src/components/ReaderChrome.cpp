#include "ReaderChrome.h"

#include <GfxRenderer.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "UITheme.h"
#include "components/AureliusHud.h"
#include "fontIds.h"

void drawReaderHead(GfxRenderer& renderer, const int left, const int right, const int top, const ReaderHead& head) {
  if (AureliusHud::active()) {
    const bool night = SETTINGS.screenInverted != 0;
    const char* title = head.bookTitle && head.bookTitle[0] ? head.bookTitle : "";
    const char* chapter = head.chapterTitle && head.chapterTitle[0] ? head.chapterTitle : nullptr;
    AureliusHud::drawReaderHeadBand(renderer, head.chapterNumber, title, night, chapter);
    return;
  }
  const int width = std::max(8, right - left);
  char kicker[96];
  snprintf(kicker, sizeof(kicker), "%s", head.firstPageOfChapter ? head.bookTitle : head.chapterTitle);
  for (char* cursor = kicker; *cursor; ++cursor) {
    if (*cursor >= 'a' && *cursor <= 'z') *cursor = static_cast<char>(*cursor - 32);
  }
  const auto kickerShown = renderer.truncatedText(UI_10_FONT_ID, kicker, width);
  renderer.drawText(UI_10_FONT_ID, left, top, kickerShown.c_str(), true);
  if (!head.firstPageOfChapter) return;

  // The chapter title stays in the body: books set their own heading there.
  int ruleY = top + renderer.getLineHeight(UI_10_FONT_ID) + 3;
  if (head.author && head.author[0]) {
    const auto author = renderer.truncatedText(UI_12_FONT_ID, head.author, width);
    renderer.drawText(UI_12_FONT_ID, left, ruleY - 1, author.c_str(), true);
    ruleY += renderer.getLineHeight(UI_12_FONT_ID) + 1;
  }
  renderer.drawLine(left, ruleY, right, ruleY, true);
}

void drawReaderFolio(GfxRenderer& renderer, const ReaderChrome& chrome, const int textRight, const int folio) {
  if (chrome.sb.textLaneVisible(chrome.clockAvailable)) return;
  int bezelTop = 0, bezelRight = 0, bezelBottom = 0, bezelLeft = 0;
  renderer.getOrientedViewableTRBL(&bezelTop, &bezelRight, &bezelBottom, &bezelLeft);
  const int viewBottom = renderer.getScreenHeight() - bezelBottom - chrome.page.paddingBottom;
  const auto place = readerStatusPlace(chrome, UITheme::getInstance().getMetrics(), bezelTop, viewBottom);
  char folioBuf[16];
  snprintf(folioBuf, sizeof(folioBuf), "%d", folio);
  const int folioW = renderer.getTextWidth(UI_12_FONT_ID, folioBuf);
  const int folioY = place.baseline - renderer.getFontAscenderSize(UI_12_FONT_ID);
  bool ink = true;
  if (AureliusHud::active()) {
    const bool night = SETTINGS.screenInverted != 0;
    ink = AureliusHud::readerPalette(night).ink;
  }
  renderer.drawText(UI_12_FONT_ID, textRight - folioW, folioY, folioBuf, ink);
}
