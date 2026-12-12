#include <gtest/gtest.h>

#include "TabHit.h"

namespace {
// The X4 Pro in Aurelius: 480 wide; header 56 + ticks 8 + readout 28 = tabs at y 92, 48 tall.
constexpr int kW = 480;
constexpr int kTop = 92;
constexpr int kH = 48;
}  // namespace

TEST(TabHit, EveryTabIsHitAcrossItsWholeHeight) {
  for (int tab = 0; tab < 4; ++tab) {
    const int cx = tab * 120 + 60;
    EXPECT_EQ(TabHit::tabAt(cx, kTop, kW, kTop, kH, 4), tab);
    EXPECT_EQ(TabHit::tabAt(cx, kTop + kH / 2, kW, kTop, kH, 4), tab);  // the middle of the pill, where a thumb lands
    EXPECT_EQ(TabHit::tabAt(cx, kTop + kH - 1, kW, kTop, kH, 4), tab);
  }
}

TEST(TabHit, SystemTabIsTheRightQuarter) {
  EXPECT_EQ(TabHit::tabAt(360, 116, kW, kTop, kH, 4), 3);
  EXPECT_EQ(TabHit::tabAt(479, 116, kW, kTop, kH, 4), 3);
  EXPECT_EQ(TabHit::tabAt(359, 116, kW, kTop, kH, 4), 2);
}

TEST(TabHit, OutsideTheStripIsNoTab) {
  EXPECT_EQ(TabHit::tabAt(60, kTop - 1, kW, kTop, kH, 4), -1);   // the readout strip above
  EXPECT_EQ(TabHit::tabAt(60, 56, kW, kTop, kH, 4), -1);         // the old (wrong) strip top
  EXPECT_EQ(TabHit::tabAt(60, kTop + kH, kW, kTop, kH, 4), -1);  // the first row below
  EXPECT_EQ(TabHit::tabAt(-1, 116, kW, kTop, kH, 4), -1);
  EXPECT_EQ(TabHit::tabAt(kW, 116, kW, kTop, kH, 4), -1);
  EXPECT_EQ(TabHit::tabAt(10, 116, kW, kTop, kH, 0), -1);
}

TEST(TabHit, LastTabTakesTheRemainder) {
  EXPECT_EQ(TabHit::slotWidth(3, 482, 4), 482 - 3 * 120);
  EXPECT_EQ(TabHit::tabAt(481, 116, 482, kTop, kH, 4), 3);
  int covered = 0;
  for (int i = 0; i < 4; ++i) covered += TabHit::slotWidth(i, 482, 4);
  EXPECT_EQ(covered, 482);
}
