#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>

namespace SleepExLibrisLayout {

struct Input {
  int screenW = 480;
  int screenH = 800;
  int headerH = 56;
  int footerH = 46;
  int sealR = 36;
  int kickerH = 16;
  int titleH = 30;
  int titleLines = 1;  // 0..2
  int authorH = 24;
  bool hasAuthor = false;
  int chapterKickerH = 16;
  bool hasChapterKicker = false;
  int chapterTitleH = 24;
  bool hasChapterTitle = false;
  bool hasBook = false;
  int pctH = 28;
  int barH = 22;
  int statRowH = 16;
  int statsCount = 2;  // 2 (STREAK, TODAY) or 3 (+ GOAL)
};

struct Plan {
  int cardX = 0;
  int cardY = 0;
  int cardW = 0;
  int cardH = 0;
  int innerX = 0;
  int innerW = 0;

  int sealCx = 0;
  int sealCy = 0;
  int sealR = 0;
  int kickerY = 0;
  int titleY0 = 0;
  int titleY1 = 0;
  int titleLines = 0;
  int authorY = 0;

  int div1Y = 0;
  int chapterKickerY = 0;
  int chapterTitleY = 0;
  int pctY = 0;
  int pagesY = 0;
  int barBoxY = 0;
  int barBoxH = 0;

  int div2Y = 0;
  int statsY[3] = {0, 0, 0};
  int statsCount = 0;

  int footerRuleY = 0;
  int footerTextY = 0;

  bool hasBook = false;
  bool hasAuthor = false;
  bool hasChapterKicker = false;
  bool hasChapterTitle = false;
  bool valid = false;
};

inline Plan computePlan(const Input& in) {
  Plan p;
  if (in.screenW < 200 || in.screenH < 320) return p;

  const int cardMarginX = 20;
  const int cardGapY = 18;
  const int innerPad = 28;
  const int topPad = 26;
  const int botPad = 24;
  const int statGap = 10;

  p.cardX = cardMarginX;
  p.cardY = in.headerH + cardGapY;
  p.cardW = in.screenW - 2 * cardMarginX;
  p.footerRuleY = in.screenH - in.footerH;
  const int cardBot = p.footerRuleY - cardGapY;
  p.cardH = cardBot - p.cardY;
  if (p.cardW <= 2 * innerPad || p.cardH < 200) return p;

  p.innerX = p.cardX + innerPad;
  p.innerW = p.cardW - 2 * innerPad;

  p.footerTextY = p.footerRuleY + std::max(2, (in.footerH - in.kickerH) / 2);

  p.statsCount = std::clamp(in.statsCount, 0, 3);
  const int statsBlockH = p.statsCount > 0 ? (p.statsCount * in.statRowH + (p.statsCount - 1) * statGap) : 0;
  const int statsTopY = cardBot - botPad - statsBlockH;
  p.div2Y = statsTopY - 20;
  for (int i = 0; i < p.statsCount; ++i) {
    p.statsY[i] = statsTopY + i * (in.statRowH + statGap);
  }

  p.hasBook = in.hasBook;
  p.hasAuthor = in.hasAuthor;
  p.hasChapterKicker = in.hasBook && in.hasChapterKicker;
  p.hasChapterTitle = in.hasBook && in.hasChapterTitle;
  p.titleLines = std::clamp(in.titleLines, 0, 2);

  p.sealR = in.sealR;
  p.sealCx = in.screenW / 2;

  if (!in.hasBook) {
    const int titleBlockH = p.titleLines > 0 ? (p.titleLines * in.titleH + (p.titleLines - 1) * 4) : 0;
    const int blockH = 2 * in.sealR + 20 + in.kickerH + 14 + titleBlockH + (in.hasAuthor ? 10 + in.authorH : 0);
    const int availTop = p.cardY + topPad;
    const int availH = p.div2Y - availTop;
    int y = availTop + std::max(0, (availH - blockH) / 2);
    p.sealCy = y + p.sealR;
    y = p.sealCy + p.sealR + 20;
    p.kickerY = y;
    y += in.kickerH + 14;
    p.titleY0 = y;
    p.titleY1 = y + in.titleH + 4;
    y += titleBlockH;
    if (in.hasAuthor) {
      p.authorY = y + 10;
    }
    p.valid = p.div2Y > y + 8;
    return p;
  }

  int y = p.cardY + topPad;
  p.sealCy = y + p.sealR;
  y = p.sealCy + p.sealR + 18;
  p.kickerY = y;
  y += in.kickerH + 14;

  p.titleY0 = y;
  p.titleY1 = y + in.titleH + 4;
  if (p.titleLines > 0) {
    y += p.titleLines * in.titleH + (p.titleLines - 1) * 4;
  }
  if (in.hasAuthor) {
    y += 8;
    p.authorY = y;
    y += in.authorH;
  }

  const int chapH = (p.hasChapterKicker ? in.chapterKickerH : 0) + (p.hasChapterKicker && p.hasChapterTitle ? 6 : 0) +
                    (p.hasChapterTitle ? in.chapterTitleH : 0);
  const int progH = in.pctH + 8 + in.barH;
  const int contentH = 1 + chapH + progH;
  const int slack = p.div2Y - y - contentH;
  if (slack < 24) return p;

  int g1 = (slack * 20) / 90;
  int g2 = chapH > 0 ? (slack * 20) / 90 : (slack * 28) / 90;
  int g3 = chapH > 0 ? (slack * 26) / 90 : 0;
  int g4 = slack - g1 - g2 - g3;
  if (g1 < 8) g1 = 8;
  if (g2 < 8) g2 = 8;
  if (chapH > 0 && g3 < 10) g3 = 10;
  if (g4 < 8) g4 = 8;

  p.div1Y = y + g1;
  int cy = p.div1Y + 1 + g2;
  if (p.hasChapterKicker) {
    p.chapterKickerY = cy;
    cy += in.chapterKickerH + (p.hasChapterTitle ? 6 : 0);
  }
  if (p.hasChapterTitle) {
    p.chapterTitleY = cy;
    cy += in.chapterTitleH;
  }
  p.pctY = cy + g3;
  p.pagesY = p.pctY + std::max(0, in.pctH - in.kickerH - 3);
  p.barBoxY = p.pctY + in.pctH + 8;
  p.barBoxH = in.barH;

  p.valid = (p.barBoxY + p.barBoxH + 8 <= p.div2Y);
  return p;
}

inline void formatStreak(int streakDays, char* buf, size_t n) {
  if (!buf || n == 0) return;
  if (streakDays < 0) streakDays = 0;
  std::snprintf(buf, n, "%d DAY%s", streakDays, streakDays == 1 ? "" : "S");
}

inline void formatToday(uint32_t pages, char* buf, size_t n) {
  if (!buf || n == 0) return;
  std::snprintf(buf, n, "%u PAGE%s READ", static_cast<unsigned>(pages), pages == 1 ? "" : "S");
}

inline void formatPages(int page, int pages, char* buf, size_t n) {
  if (!buf || n == 0) return;
  if (pages <= 0 || page <= 0) {
    buf[0] = '\0';
    return;
  }
  std::snprintf(buf, n, "%d / %d PAGES", std::min(page, pages), pages);
}

inline void formatGoal(bool finished, bool hasEstimate, uint32_t remainingToday, uint32_t totalPagesLeft, char* buf,
                       size_t n) {
  if (!buf || n == 0) return;
  if (finished) {
    std::snprintf(buf, n, "COMPLETE");
  } else if (!hasEstimate) {
    std::snprintf(buf, n, "ACTIVE");
  } else if (remainingToday == 0) {
    std::snprintf(buf, n, "QUOTA MET");
  } else if (totalPagesLeft > 0) {
    std::snprintf(buf, n, "ON TRACK // %u LEFT", static_cast<unsigned>(remainingToday));
  } else {
    std::snprintf(buf, n, "%u LEFT TODAY", static_cast<unsigned>(remainingToday));
  }
}

}  // namespace SleepExLibrisLayout
