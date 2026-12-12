#pragma once

// Hit-testing for a full-width strip of equal tabs (Settings' Display / Reader /
// Controls / System). Same slot math the strip is drawn with: pageW / count wide,
// the last tab takes the remainder.

namespace TabHit {

inline int slotLeft(int index, int pageW, int count) { return count > 0 ? index * (pageW / count) : 0; }

inline int slotWidth(int index, int pageW, int count) {
  if (count <= 0) return 0;
  const int slot = pageW / count;
  return index + 1 == count ? pageW - index * slot : slot;
}

// Tab under the point (x, y), or -1 when it is outside the strip (stripTop..stripTop+stripH).
inline int tabAt(int x, int y, int pageW, int stripTop, int stripH, int count) {
  if (count <= 0 || pageW <= 0 || x < 0 || x >= pageW || y < stripTop || y >= stripTop + stripH) return -1;
  for (int i = 0; i < count; ++i) {
    if (x < slotLeft(i, pageW, count) + slotWidth(i, pageW, count)) return i;
  }
  return -1;
}

}  // namespace TabHit
