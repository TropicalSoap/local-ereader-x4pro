#pragma once

// The Aurelius HUD paints its lists itself (AureliusHud::paintSpicyRows): fixed
// rows, no gaps, from a list top. Taps are routed by the FreeInkUI list that is
// built underneath. Both must use the same row geometry, or a tap lands on the
// wrong row (or between rows) the further down the list it is.

namespace HudRows {

constexpr int kRowH = 72;  // painted row height
constexpr int kGap = 0;    // painted rows touch

inline int stride() { return kRowH + kGap; }

// Top of painted row k (k = 0 is the first visible row).
inline int rowTop(int listTop, int k) { return listTop + k * stride(); }

// Visible row k under y, or -1 (above the list, past the rows drawn, or between rows).
inline int rowAt(int y, int listTop, int drawnRows) {
  if (y < listTop || drawnRows <= 0) return -1;
  const int rel = y - listTop;
  const int k = rel / stride();
  if (k >= drawnRows || rel % stride() >= kRowH) return -1;
  return k;
}

}  // namespace HudRows
