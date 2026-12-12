#pragma once

#include <cstddef>
#include <cstdio>

namespace EndOfBookStamp {

struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;

  bool contains(int px, int py) const { return w > 0 && h > 0 && px >= x && px < x + w && py >= y && py < y + h; }
};

enum class Target : int { None = -1, NextBook = 0, Library = 1, Goals = 2, MoreBooks = 3 };

struct Layout {
  bool compact = false;
  int markCx = 0;
  int markCy = 0;
  int markSize = 96;
  int kickerY = 0;
  int ruleY = 0;
  int ruleHalfW = 40;
  int titleY = 0;
  int authorY = 0;
  int statsY = 0;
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

inline Layout computeLayout(int pageW, int pageH, bool hasAuthor) {
  Layout lay;
  lay.compact = pageH < 600;
  lay.markCx = pageW / 2;
  lay.bar = Rect{0, pageH - 56, pageW, 56};
  const int cardX = 12;
  const int cardW = pageW > 24 ? pageW - 24 : pageW;

  if (lay.compact) {
    lay.markSize = 45;
    lay.markCy = 88;
    lay.kickerY = 122;
    lay.ruleY = 156;
    lay.titleY = 166;
    lay.authorY = 192;
    lay.statsY = hasAuthor ? 222 : 200;
    lay.hintY = lay.bar.y - 28;
    const int cardH = 68;
    lay.nextCard = Rect{cardX, lay.hintY - 14 - cardH, cardW, cardH};
  } else {
    lay.markSize = 96;
    lay.markCy = 190;
    lay.kickerY = 326;
    lay.ruleY = 364;
    lay.titleY = 380;
    lay.authorY = 406;
    lay.statsY = hasAuthor ? 452 : 430;
    lay.hintY = lay.bar.y - 38;
    const int cardH = 76;
    lay.nextCard = Rect{cardX, lay.hintY - 22 - cardH, cardW, cardH};
  }
  return lay;
}

inline int targetCount(bool hasNextBook) { return hasNextBook ? 4 : 3; }

inline Target targetForIndex(int index, bool hasNextBook) {
  if (index < 0) return Target::None;
  if (hasNextBook) {
    switch (index) {
      case 0:
        return Target::NextBook;
      case 1:
        return Target::Library;
      case 2:
        return Target::Goals;
      case 3:
        return Target::MoreBooks;
      default:
        return Target::None;
    }
  }
  switch (index) {
    case 0:
      return Target::Library;
    case 1:
      return Target::Goals;
    case 2:
      return Target::MoreBooks;
    default:
      return Target::None;
  }
}

inline int indexForTarget(Target t, bool hasNextBook) {
  if (hasNextBook) {
    switch (t) {
      case Target::NextBook:
        return 0;
      case Target::Library:
        return 1;
      case Target::Goals:
        return 2;
      case Target::MoreBooks:
        return 3;
      default:
        return -1;
    }
  }
  switch (t) {
    case Target::Library:
      return 0;
    case Target::Goals:
      return 1;
    case Target::MoreBooks:
      return 2;
    default:
      return -1;
  }
}

inline Target hitTest(const Layout& lay, bool hasNextBook, int px, int py) {
  if (hasNextBook && lay.nextCard.contains(px, py)) return Target::NextBook;
  if (lay.barSlot(0).contains(px, py)) return Target::Library;
  if (lay.barSlot(1).contains(px, py)) return Target::Goals;
  if (lay.barSlot(2).contains(px, py)) return Target::MoreBooks;
  return Target::None;
}

inline void formatStats(char* buf, size_t n, int streak, int finishedCount) {
  if (!buf || n == 0) return;
  if (finishedCount < 1) finishedCount = 1;
  if (streak > 0) {
    std::snprintf(buf, n, "%d-DAY STREAK  //  %d FINISHED", streak, finishedCount);
  } else {
    std::snprintf(buf, n, "%d BOOK%s FINISHED", finishedCount, finishedCount == 1 ? "" : "S");
  }
}

}  // namespace EndOfBookStamp
