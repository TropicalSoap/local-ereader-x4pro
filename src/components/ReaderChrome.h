#pragma once

#include "CrossPointSettings.h"
#include "components/themes/BaseTheme.h"

struct PageBits {
  float bookProgress = 0;
  int currentPage = 0;
  int pageCount = 0;
  bool bookmarked = false;
  bool pageCountEstimated = false;
  int paddingBottom = 0;
  int captionYOffset = 0;
  bool fillMargin = true;
  // XTC only: the status line along the top edge, with its rule under it.
  bool statusOnTop = false;
  const char* centerText = nullptr;
};

struct ReaderChrome {
  CrossPointSettings::StatusBarSpec sb;
  PageBits page;
  bool clockAvailable = false;

  static ReaderChrome make(CrossPointSettings::StatusBarSpec sb, PageBits page, bool clockAvailable);
};

inline ReaderChrome ReaderChrome::make(CrossPointSettings::StatusBarSpec sb, PageBits page, const bool clockAvailable) {
  if (sb.titleMode != CrossPointSettings::BOOK_TITLE) sb.titleMode = CrossPointSettings::HIDE_TITLE;
  ReaderChrome chrome;
  chrome.sb = sb;
  chrome.page = page;
  chrome.clockAvailable = clockAvailable;
  return chrome;
}

// Band above the body on every page: the running head, or a chapter's opening block.
constexpr int kReaderPageHeadH = 88;

// The reader footer, bottom up from the viewable edge: the progress bar when shown, the status line, its rule, then
// the body, kReaderFootGapPx apart. The status digits and the battery icon are both metrics.batteryHeight tall.
// With the status line hidden, the folio sits on its baseline.
constexpr int kReaderFootGapPx = 8;

struct StatusPlace {
  int baseline;  // the status line's baseline, and the folio's
  int ruleY;     // the rule between the status line and the page
  int pageEdge;  // one past the body's last row under a footer; the page's first row under a top status line
};

inline int readerBarHeight(const CrossPointSettings::StatusBarSpec& sb) {
  return sb.showsProgressBar() ? sb.progressBarHeightPx : 0;
}

// Rows from the viewable edge to the body.
inline int readerFootHeight(const CrossPointSettings::StatusBarSpec& sb, const ThemeMetrics& metrics) {
  return readerBarHeight(sb) + 3 * kReaderFootGapPx + metrics.batteryHeight + 1;
}

// viewTop and viewBottom bound the rows the bezel leaves visible.
inline StatusPlace readerStatusPlace(const ReaderChrome& chrome, const ThemeMetrics& metrics, const int viewTop,
                                     const int viewBottom) {
  StatusPlace place{};
  if (chrome.page.statusOnTop) {
    place.baseline = viewTop + kReaderFootGapPx + metrics.batteryHeight;
    place.ruleY = place.baseline + kReaderFootGapPx;
    place.pageEdge = place.ruleY + 1 + kReaderFootGapPx;
  } else {
    place.pageEdge = viewBottom - readerFootHeight(chrome.sb, metrics);
    place.ruleY = place.pageEdge + kReaderFootGapPx;
    place.baseline = viewBottom - readerBarHeight(chrome.sb) - kReaderFootGapPx;
  }
  return place;
}

// What to add to the bottom bezel inset so the body ends above the footer.
inline int readerBottomExtra(const CrossPointSettings::StatusBarSpec& sb, const ThemeMetrics& metrics,
                             const int screenMargin) {
  const int foot = readerFootHeight(sb, metrics);
  return foot > screenMargin ? foot : screenMargin;
}

struct ReaderHead {
  const char* bookTitle = "";
  const char* chapterTitle = "";
  const char* author = "";
  bool firstPageOfChapter = false;
  int chapterNumber = 0;  // 1-based TOC index; 0 when unknown
};

// The caps running head; on a chapter's first page, the opening block and its rule.
void drawReaderHead(GfxRenderer& renderer, int left, int right, int top, const ReaderHead& head);
// The page number on the status line's baseline, when the status line does not show it.
void drawReaderFolio(GfxRenderer& renderer, const ReaderChrome& chrome, int textRight, int folio);
