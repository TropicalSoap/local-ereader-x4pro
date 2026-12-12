#include <gtest/gtest.h>

#include "TouchButtons.h"

using TouchButtons::Box;

namespace {
constexpr int kW = 480;  // X4 Pro, portrait
constexpr int kH = 800;
}  // namespace

TEST(TouchButtons, TwoButtonsFillTheRowWithoutOverlap) {
  const Box a = TouchButtons::slot(kW, kH, 2, 0);
  const Box b = TouchButtons::slot(kW, kH, 2, 1);
  EXPECT_EQ(a.x, TouchButtons::kMargin);
  EXPECT_EQ(a.y, b.y);
  EXPECT_EQ(a.h, b.h);
  EXPECT_EQ(b.x + b.w, kW - TouchButtons::kMargin);
  EXPECT_EQ(b.x - (a.x + a.w), TouchButtons::kGap);
  EXPECT_GE(a.w, 150);
  EXPECT_GE(b.w, 150);
}

TEST(TouchButtons, ButtonsAreThumbSizedAndOnScreen) {
  for (int count = 1; count <= 2; ++count) {
    for (int i = 0; i < count; ++i) {
      const Box b = TouchButtons::slot(kW, kH, count, i);
      EXPECT_GE(b.h, 56);
      EXPECT_GE(b.x, 0);
      EXPECT_LE(b.x + b.w, kW);
      EXPECT_LE(b.y + b.h, kH - TouchButtons::kBottom + 1);
      EXPECT_GT(b.y, kH / 2);  // in the lower half, clear of the card above
    }
  }
}

TEST(TouchButtons, ALoneButtonIsCentred) {
  const Box b = TouchButtons::slot(kW, kH, 1, 0);
  EXPECT_EQ(b.w, TouchButtons::kSingleW);
  EXPECT_EQ(b.x * 2 + b.w, kW);
}

TEST(TouchButtons, TapsHitExactlyTheDrawnRectangles) {
  for (int count = 1; count <= 2; ++count) {
    for (int i = 0; i < count; ++i) {
      const Box b = TouchButtons::slot(kW, kH, count, i);
      EXPECT_EQ(TouchButtons::hit(kW, kH, count, b.x + b.w / 2, b.y + b.h / 2), i);
      EXPECT_EQ(TouchButtons::hit(kW, kH, count, b.x, b.y), i);                      // top-left pixel
      EXPECT_EQ(TouchButtons::hit(kW, kH, count, b.x + b.w - 1, b.y + b.h - 1), i);  // bottom-right pixel
      EXPECT_EQ(TouchButtons::hit(kW, kH, count, b.x - 1, b.y + b.h / 2), -1);       // just left
      EXPECT_EQ(TouchButtons::hit(kW, kH, count, b.x + b.w / 2, b.y - 1), -1);       // just above
      EXPECT_EQ(TouchButtons::hit(kW, kH, count, b.x + b.w / 2, b.y + b.h), -1);     // just below
    }
  }
}

TEST(TouchButtons, TheGapBetweenTwoButtonsIsNoButton) {
  const Box a = TouchButtons::slot(kW, kH, 2, 0);
  EXPECT_EQ(TouchButtons::hit(kW, kH, 2, a.x + a.w + TouchButtons::kGap / 2, a.y + a.h / 2), -1);
  EXPECT_EQ(TouchButtons::hit(kW, kH, 2, 2, a.y + a.h / 2), -1);  // the screen margin
}

TEST(TouchButtons, NothingToHitWithNoButtons) {
  EXPECT_EQ(TouchButtons::hit(kW, kH, 0, 240, 700), -1);
  EXPECT_EQ(TouchButtons::slot(kW, kH, 2, 2).w, 0);
}
