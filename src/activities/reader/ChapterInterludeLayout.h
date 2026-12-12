#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace ChapterInterlude {

struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;

  bool contains(int px, int py) const { return w > 0 && h > 0 && px >= x && px < x + w && py >= y && py < y + h; }
};

enum class Target : int { None = -1, NextChapter = 0, Bookmarks = 1, LastPage = 2 };

struct TriggerInput {
  bool enabled = true;
  bool aureliusActive = true;
  bool autoTurnActive = false;
  bool hasSection = true;
  bool atLastPageOfSection = true;
  int currentSpineIndex = 0;
  int spineCount = 0;
  int tocCount = 0;
  int curTocIdx = -1;
  int nextTocIdx = -1;
};

inline bool shouldTrigger(const TriggerInput& in) {
  if (!in.enabled || !in.aureliusActive || in.autoTurnActive || !in.hasSection || !in.atLastPageOfSection) {
    return false;
  }
  if (in.spineCount <= 1 || in.currentSpineIndex < 0 || in.currentSpineIndex + 1 >= in.spineCount) {
    return false;
  }
  if (in.tocCount <= 1 || in.curTocIdx < 0 || in.nextTocIdx <= in.curTocIdx) {
    return false;
  }
  return true;
}

inline int targetCount() { return 3; }

inline Target targetForIndex(int index) {
  switch (index) {
    case 0:
      return Target::NextChapter;
    case 1:
      return Target::Bookmarks;
    case 2:
      return Target::LastPage;
    default:
      return Target::None;
  }
}

inline int indexForTarget(Target t) {
  switch (t) {
    case Target::NextChapter:
      return 0;
    case Target::Bookmarks:
      return 1;
    case Target::LastPage:
      return 2;
    default:
      return -1;
  }
}

struct Layout {
  bool compact = false;
  Rect frame{};
  int markCx = 0;
  int markCy = 0;
  int markSize = 45;
  int bracketSize = 72;
  int kickerY = 0;
  int ruleY = 0;
  int ruleHalfW = 48;
  int titleY = 0;
  int titleStep = 24;
  int bookAuthorY = 0;
  int sectionY = 0;
  int labelX = 28;
  int valueX = 140;
  int rowsY0 = 0;
  int rowStep = 28;
  int segBarX = 28;
  int segBarY = 0;
  int segBarW = 0;
  int segBarH = 16;
  Rect nextCard{};
  int hintY = 0;
  Rect bar{};

  Rect barSlot(int slot) const {
    if (slot < 0 || slot > 2 || bar.w <= 0) return {};
    const int x0 = (bar.w * slot) / 3;
    const int x1 = (bar.w * (slot + 1)) / 3;
    return Rect{x0, bar.y, x1 - x0, bar.h};
  }
};

inline Layout computeLayout(int pageW, int pageH, bool hasBookLine, int titleLines, int lhTitle, int lhSub, int lh10,
                            int lh12) {
  Layout lay;
  lay.compact = pageH < 600;
  lay.markCx = pageW / 2;
  lay.bar = Rect{0, pageH - 56, pageW, 56};
  const int safeLines = std::clamp(titleLines, 1, 2);
  const int safeTitleH = std::max(16, lhTitle);
  const int safeSubH = std::max(14, lhSub);
  const int safe10H = std::max(12, lh10);
  const int safe12H = std::max(14, lh12);

  if (lay.compact) {
    lay.frame = Rect{14, 50, std::max(16, pageW - 28), std::max(16, lay.bar.y - 58)};
    lay.markSize = 25;
    lay.bracketSize = 0;
    lay.markCy = 67;
    lay.kickerY = 84;
    lay.ruleY = lay.kickerY + safe12H + 2;
    lay.titleY = lay.ruleY + 6;
    lay.titleStep = safeTitleH + 2;
    lay.bookAuthorY = lay.titleY + safeLines * lay.titleStep + 2;
    lay.hintY = lay.bar.y - safe10H - 10;
    const int cardH = 56;
    lay.nextCard = Rect{26, lay.hintY - 8 - cardH, std::max(16, pageW - 52), cardH};
    lay.labelX = 28;
    lay.valueX = std::min(156, pageW / 3);
    lay.rowStep = std::max(18, safe10H + 2);
    lay.segBarX = 28;
    lay.segBarW = std::max(16, pageW - 56);
    lay.segBarH = 10;
    const int desiredSectionY = lay.bookAuthorY + (hasBookLine ? safeSubH + 6 : 4);
    const int maxSegBarY = lay.nextCard.y - 10 - lay.segBarH;
    const int blockH = (safe10H + 6) + 3 * lay.rowStep + 4;
    lay.sectionY = std::min(desiredSectionY, maxSegBarY - blockH);
    const int minSectionY = lay.bookAuthorY + (hasBookLine ? safeSubH + 2 : 2);
    if (lay.sectionY < minSectionY) lay.sectionY = minSectionY;
    lay.rowsY0 = lay.sectionY + safe10H + 6;
    lay.segBarY = std::min(maxSegBarY, lay.rowsY0 + 3 * lay.rowStep + 4);
  } else {
    lay.frame = Rect{14, 64, std::max(16, pageW - 28), std::max(16, lay.bar.y - 78)};
    lay.markSize = 45;
    lay.bracketSize = 72;
    lay.markCy = 116;
    lay.kickerY = 168;
    lay.ruleY = lay.kickerY + safe12H + 8;
    lay.titleY = lay.ruleY + 12;
    lay.titleStep = safeTitleH + 2;
    lay.bookAuthorY = lay.titleY + safeLines * lay.titleStep + 4;
    lay.hintY = lay.bar.y - safe10H - 30;
    const int cardH = 84;
    lay.nextCard = Rect{28, lay.hintY - 20 - cardH, std::max(16, pageW - 56), cardH};
    lay.labelX = 28;
    lay.valueX = 138;
    lay.rowStep = std::max(26, safe10H + 10);
    lay.segBarX = 28;
    lay.segBarW = std::max(16, pageW - 56);
    lay.segBarH = 16;

    const int desiredSectionY = lay.bookAuthorY + (hasBookLine ? safeSubH + 20 : 14);
    const int maxSegBarY = lay.nextCard.y - 26 - lay.segBarH;
    const int blockH = (safe10H + 14) + 3 * lay.rowStep + 12;
    lay.sectionY = std::min(desiredSectionY, maxSegBarY - blockH);
    const int minSectionY = lay.bookAuthorY + (hasBookLine ? safeSubH + 8 : 6);
    if (lay.sectionY < minSectionY) {
      lay.sectionY = minSectionY;
    }
    lay.rowsY0 = lay.sectionY + safe10H + 14;
    lay.segBarY = std::min(maxSegBarY, lay.rowsY0 + 3 * lay.rowStep + 12);
  }
  return lay;
}

inline Target hitTest(const Layout& lay, int px, int py) {
  if (lay.nextCard.contains(px, py)) return Target::NextChapter;
  if (lay.barSlot(0).contains(px, py)) return Target::NextChapter;
  if (lay.barSlot(1).contains(px, py)) return Target::Bookmarks;
  if (lay.barSlot(2).contains(px, py)) return Target::LastPage;
  return Target::None;
}

inline int estimateNextChapterPages(size_t curSpineBytes, int curPages, size_t nextSpineBytes) {
  if (curSpineBytes == 0 || curPages <= 0 || nextSpineBytes == 0) return 0;
  const uint64_t num = static_cast<uint64_t>(curPages) * static_cast<uint64_t>(nextSpineBytes) + curSpineBytes / 2;
  const int est = static_cast<int>(num / curSpineBytes);
  return std::clamp(est, 1, 999);
}

inline int computeBookPercent(float progress) {
  const int pct = static_cast<int>(progress * 100.0f + 0.5f);
  return std::clamp(pct, 0, 100);
}

inline bool hasMeasurablePace(unsigned long elapsedMs, int pagesRead) { return elapsedMs >= 20000UL && pagesRead >= 2; }

inline void formatTimePace(char* buf, size_t n, unsigned long elapsedMs, int pagesRead) {
  if (!buf || n == 0) return;
  if (elapsedMs < 60000UL) {
    if (hasMeasurablePace(elapsedMs, pagesRead)) {
      const double mins = static_cast<double>(elapsedMs) / 60000.0;
      const double pace = static_cast<double>(pagesRead) / mins;
      std::snprintf(buf, n, "< 1 MIN  (%.1f P/MIN)", pace);
    } else {
      std::snprintf(buf, n, "< 1 MIN");
    }
    return;
  }
  const unsigned long minsRounded = (elapsedMs + 30000UL) / 60000UL;
  if (hasMeasurablePace(elapsedMs, pagesRead)) {
    const double mins = static_cast<double>(elapsedMs) / 60000.0;
    const double pace = static_cast<double>(pagesRead) / mins;
    std::snprintf(buf, n, "%lu MIN  (%.1f P/MIN)", minsRounded, pace);
  } else {
    std::snprintf(buf, n, "%lu MIN", minsRounded);
  }
}

inline void formatPagesRead(char* buf, size_t n, int pagesRead) {
  if (!buf || n == 0) return;
  const int safePages = std::max(1, pagesRead);
  std::snprintf(buf, n, "%d %s READ", safePages, safePages == 1 ? "PAGE" : "PAGES");
}

inline void formatTodayStreak(char* buf, size_t n, int todayPages, int streakDays) {
  if (!buf || n == 0) return;
  const int safeToday = std::max(0, todayPages);
  if (streakDays > 0) {
    std::snprintf(buf, n, "%d %s  //  %d-DAY STREAK", safeToday, safeToday == 1 ? "PAGE" : "PAGES", streakDays);
  } else {
    std::snprintf(buf, n, "%d %s", safeToday, safeToday == 1 ? "PAGE" : "PAGES");
  }
}

inline void formatNextSubtitle(char* buf, size_t n, const char* nextTitle, int estPages, unsigned long elapsedMs,
                               int pagesRead) {
  if (!buf || n == 0) return;
  const char* safeTitle = (nextTitle && nextTitle[0]) ? nextTitle : "Next Chapter";
  if (estPages <= 0) {
    std::snprintf(buf, n, "%s", safeTitle);
    return;
  }
  if (hasMeasurablePace(elapsedMs, pagesRead)) {
    const double mins = static_cast<double>(elapsedMs) / 60000.0;
    const double pace = static_cast<double>(pagesRead) / mins;
    if (pace >= 0.2) {
      const int estMins = std::max(1, static_cast<int>(static_cast<double>(estPages) / pace + 0.5));
      std::snprintf(buf, n, "%s  (~%d %s, ~%dm)", safeTitle, estPages, estPages == 1 ? "page" : "pages", estMins);
      return;
    }
  }
  std::snprintf(buf, n, "%s  (~%d %s)", safeTitle, estPages, estPages == 1 ? "page" : "pages");
}

inline std::string sanitizeSingleLine(const std::string& raw) {
  std::string out;
  out.reserve(raw.size());
  bool prevSpace = true;
  for (unsigned char ch : raw) {
    if (ch == '\n' || ch == '\r' || ch == '\t' || ch == ' ') {
      if (!prevSpace) {
        out.push_back(' ');
        prevSpace = true;
      }
    } else if (ch >= 0x20) {
      out.push_back(static_cast<char>(ch));
      prevSpace = false;
    }
  }
  if (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

}  // namespace ChapterInterlude
