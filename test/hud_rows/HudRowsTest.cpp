#include <gtest/gtest.h>

#include "HudRows.h"

namespace {
// Settings > System on the X4 Pro: the first row starts under the tab strip (y 140).
constexpr int kTop = 140;
}  // namespace

TEST(HudRows, TheCenterOfEveryPaintedRowHitsThatRow) {
  for (int k = 0; k < 8; ++k) {
    const int y = HudRows::rowTop(kTop, k) + HudRows::kRowH / 2;
    EXPECT_EQ(HudRows::rowAt(y, kTop, 8), k) << "row " << k;
  }
}

TEST(HudRows, RowsDeepInTheListAreReachableToo) {
  // Bluetooth Sync sits several rows down System. With rows of any other stride
  // than the painted one, row 5's center fell on its neighbour or between rows.
  const int y = HudRows::rowTop(kTop, 5) + HudRows::kRowH / 2;
  EXPECT_EQ(HudRows::rowAt(y, kTop, 10), 5);
  EXPECT_EQ(HudRows::rowAt(y + HudRows::kRowH, kTop, 10), 6);
  EXPECT_EQ(HudRows::rowAt(y - HudRows::kRowH, kTop, 10), 4);
}

TEST(HudRows, OutsideTheListIsNoRow) {
  EXPECT_EQ(HudRows::rowAt(kTop - 1, kTop, 8), -1);
  EXPECT_EQ(HudRows::rowAt(HudRows::rowTop(kTop, 8), kTop, 8), -1);  // first undrawn row
  EXPECT_EQ(HudRows::rowAt(kTop, kTop, 0), -1);
}

TEST(HudRows, PaintedRowsTouchSoThereIsNoDeadGap) {
  EXPECT_EQ(HudRows::kGap, 0);
  EXPECT_EQ(HudRows::stride(), HudRows::kRowH);
  EXPECT_EQ(HudRows::rowAt(HudRows::rowTop(kTop, 3) - 1, kTop, 8), 2);  // last pixel of row 2
  EXPECT_EQ(HudRows::rowAt(HudRows::rowTop(kTop, 3), kTop, 8), 3);
}
