#pragma once

// One row of big on-screen buttons along the bottom of a full-screen dialog
// (Pair phone, Forget phone). The same function gives the rectangles that are
// drawn and the ones taps are tested against, so they cannot disagree.
// Index 0 is the left button (Cancel); the last one is the primary action.

namespace TouchButtons {

struct Box {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
};

constexpr int kHeight = 60;    // thumb-sized
constexpr int kMargin = 24;    // from the screen edges
constexpr int kGap = 16;       // between two buttons
constexpr int kBottom = 56;    // from the bottom edge
constexpr int kSingleW = 280;  // a lone button is centred at this width

inline int rowTop(int pageH) { return pageH - kBottom - kHeight; }

inline Box slot(int pageW, int pageH, int count, int index) {
  Box b;
  if (count <= 0 || index < 0 || index >= count || pageW <= 2 * kMargin) return b;
  b.y = rowTop(pageH);
  b.h = kHeight;
  if (count == 1) {
    b.w = kSingleW < pageW - 2 * kMargin ? kSingleW : pageW - 2 * kMargin;
    b.x = (pageW - b.w) / 2;
    return b;
  }
  const int each = (pageW - 2 * kMargin - (count - 1) * kGap) / count;
  b.x = kMargin + index * (each + kGap);
  b.w = index + 1 == count ? pageW - kMargin - b.x : each;
  return b;
}

inline bool inside(const Box& b, int x, int y) {
  return b.w > 0 && x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h;
}

// Button under (x, y) or -1.
inline int hit(int pageW, int pageH, int count, int x, int y) {
  for (int i = 0; i < count; ++i) {
    if (inside(slot(pageW, pageH, count, i), x, y)) return i;
  }
  return -1;
}

}  // namespace TouchButtons
