#include <gtest/gtest.h>

#include <string>

#include "activities/reader/EndOfBookStampLayout.h"

namespace {

TEST(EndOfBookStamp, PortraitAndLandscapeLayoutStayInsideBounds) {
  for (int h : {800, 480}) {
    const int w = (h == 800) ? 480 : 800;
    for (bool hasAuthor : {true, false}) {
      const auto lay = EndOfBookStamp::computeLayout(w, h, hasAuthor);
      EXPECT_GE(lay.markCy - lay.markSize / 2, 64);
      EXPECT_LT(lay.kickerY, lay.ruleY);
      EXPECT_LT(lay.ruleY, lay.titleY);
      if (hasAuthor) {
        EXPECT_LT(lay.titleY, lay.authorY);
        EXPECT_LT(lay.authorY, lay.statsY);
      } else {
        EXPECT_LT(lay.titleY, lay.statsY);
      }
      EXPECT_LT(lay.statsY, lay.nextCard.y);
      EXPECT_LE(lay.nextCard.y + lay.nextCard.h, lay.hintY);
      EXPECT_LT(lay.hintY, lay.bar.y);
      EXPECT_EQ(lay.bar.y + lay.bar.h, h);
    }
  }
}

TEST(EndOfBookStamp, TargetIndexAndHitTesting) {
  const auto lay = EndOfBookStamp::computeLayout(480, 800, true);
  EXPECT_EQ(EndOfBookStamp::targetCount(true), 4);
  EXPECT_EQ(EndOfBookStamp::targetCount(false), 3);

  EXPECT_EQ(EndOfBookStamp::targetForIndex(0, true), EndOfBookStamp::Target::NextBook);
  EXPECT_EQ(EndOfBookStamp::targetForIndex(1, true), EndOfBookStamp::Target::Library);
  EXPECT_EQ(EndOfBookStamp::targetForIndex(2, true), EndOfBookStamp::Target::Goals);
  EXPECT_EQ(EndOfBookStamp::targetForIndex(3, true), EndOfBookStamp::Target::MoreBooks);

  EXPECT_EQ(EndOfBookStamp::targetForIndex(0, false), EndOfBookStamp::Target::Library);
  EXPECT_EQ(EndOfBookStamp::targetForIndex(1, false), EndOfBookStamp::Target::Goals);
  EXPECT_EQ(EndOfBookStamp::targetForIndex(2, false), EndOfBookStamp::Target::MoreBooks);

  EXPECT_EQ(EndOfBookStamp::hitTest(lay, true, 240, lay.nextCard.y + 20), EndOfBookStamp::Target::NextBook);
  EXPECT_EQ(EndOfBookStamp::hitTest(lay, false, 240, lay.nextCard.y + 20), EndOfBookStamp::Target::None);
  EXPECT_EQ(EndOfBookStamp::hitTest(lay, true, 80, lay.bar.y + 20), EndOfBookStamp::Target::Library);
  EXPECT_EQ(EndOfBookStamp::hitTest(lay, true, 240, lay.bar.y + 20), EndOfBookStamp::Target::Goals);
  EXPECT_EQ(EndOfBookStamp::hitTest(lay, true, 400, lay.bar.y + 20), EndOfBookStamp::Target::MoreBooks);
  EXPECT_EQ(EndOfBookStamp::hitTest(lay, true, 240, 200), EndOfBookStamp::Target::None);
}

TEST(EndOfBookStamp, StatsFormatting) {
  char buf[64];
  EndOfBookStamp::formatStats(buf, sizeof(buf), 12, 2);
  EXPECT_STREQ(buf, "12-DAY STREAK  //  2 FINISHED");

  EndOfBookStamp::formatStats(buf, sizeof(buf), 0, 1);
  EXPECT_STREQ(buf, "1 BOOK FINISHED");
}

}  // namespace
