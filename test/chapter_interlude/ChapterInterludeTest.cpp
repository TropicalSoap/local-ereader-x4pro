#include <gtest/gtest.h>

#include <string>

#include "activities/reader/ChapterInterludeLayout.h"

namespace {

TEST(ChapterInterlude, PortraitAndLandscapeLayoutStayInsideBounds) {
  for (int h : {800, 480}) {
    const int w = (h == 800) ? 480 : 800;
    for (bool hasBookLine : {true, false}) {
      for (int titleLines : {1, 2}) {
        const int lhTitle = (titleLines == 1) ? 38 : 30;
        const int lhSub = 22;
        const int lh10 = 18;
        const int lh12 = 22;
        const auto lay = ChapterInterlude::computeLayout(w, h, hasBookLine, titleLines, lhTitle, lhSub, lh10, lh12);
        EXPECT_GE(lay.frame.y, 44);
        EXPECT_GE(lay.markCy - lay.markSize / 2, lay.frame.y);
        EXPECT_LT(lay.kickerY, lay.ruleY);
        EXPECT_LT(lay.ruleY, lay.titleY);
        if (hasBookLine) {
          EXPECT_LE(lay.titleY + titleLines * lay.titleStep, lay.bookAuthorY);
          EXPECT_LE(lay.bookAuthorY + lhSub, lay.sectionY);
        } else {
          EXPECT_LE(lay.titleY + titleLines * lay.titleStep, lay.sectionY);
        }
        EXPECT_LT(lay.sectionY, lay.rowsY0);
        EXPECT_LE(lay.rowsY0 + 3 * lay.rowStep, lay.segBarY);
        EXPECT_LT(lay.segBarY + lay.segBarH, lay.nextCard.y);
        EXPECT_LE(lay.nextCard.y + lay.nextCard.h, lay.hintY);
        EXPECT_LE(lay.hintY + lh10, lay.frame.y + lay.frame.h);
        EXPECT_LE(lay.frame.y + lay.frame.h, lay.bar.y);
        EXPECT_EQ(lay.bar.y + lay.bar.h, h);
      }
    }
  }
}

TEST(ChapterInterlude, TriggerGuards) {
  ChapterInterlude::TriggerInput base;
  base.enabled = true;
  base.aureliusActive = true;
  base.autoTurnActive = false;
  base.hasSection = true;
  base.atLastPageOfSection = true;
  base.currentSpineIndex = 1;
  base.spineCount = 5;
  base.tocCount = 4;
  base.curTocIdx = 0;
  base.nextTocIdx = 1;
  EXPECT_TRUE(ChapterInterlude::shouldTrigger(base));

  {
    auto t = base;
    t.enabled = false;
    EXPECT_FALSE(ChapterInterlude::shouldTrigger(t));
  }
  {
    auto t = base;
    t.aureliusActive = false;
    EXPECT_FALSE(ChapterInterlude::shouldTrigger(t));
  }
  {
    auto t = base;
    t.autoTurnActive = true;
    EXPECT_FALSE(ChapterInterlude::shouldTrigger(t));
  }
  {
    auto t = base;
    t.atLastPageOfSection = false;
    EXPECT_FALSE(ChapterInterlude::shouldTrigger(t));
  }
  {
    // End of book (last spine) must fall through to E2 EndOfBookOptions.
    auto t = base;
    t.currentSpineIndex = 4;
    t.nextTocIdx = -1;
    EXPECT_FALSE(ChapterInterlude::shouldTrigger(t));
  }
  {
    // Books without chapters or single-chapter books must not trigger.
    auto t = base;
    t.tocCount = 1;
    EXPECT_FALSE(ChapterInterlude::shouldTrigger(t));
    t.tocCount = 0;
    EXPECT_FALSE(ChapterInterlude::shouldTrigger(t));
  }
  {
    // Front matter before TOC chapter 0 must not trigger.
    auto t = base;
    t.curTocIdx = -1;
    EXPECT_FALSE(ChapterInterlude::shouldTrigger(t));
  }
  {
    // Multi-spine split within the same chapter must not trigger.
    auto t = base;
    t.nextTocIdx = base.curTocIdx;
    EXPECT_FALSE(ChapterInterlude::shouldTrigger(t));
  }
}

TEST(ChapterInterlude, TargetIndexAndHitTesting) {
  const auto lay = ChapterInterlude::computeLayout(480, 800, true, 1, 38, 22, 18, 22);
  EXPECT_EQ(ChapterInterlude::targetCount(), 3);
  EXPECT_EQ(ChapterInterlude::targetForIndex(0), ChapterInterlude::Target::NextChapter);
  EXPECT_EQ(ChapterInterlude::targetForIndex(1), ChapterInterlude::Target::Bookmarks);
  EXPECT_EQ(ChapterInterlude::targetForIndex(2), ChapterInterlude::Target::LastPage);
  EXPECT_EQ(ChapterInterlude::targetForIndex(3), ChapterInterlude::Target::None);

  EXPECT_EQ(ChapterInterlude::hitTest(lay, 240, lay.nextCard.y + 20), ChapterInterlude::Target::NextChapter);
  EXPECT_EQ(ChapterInterlude::hitTest(lay, 80, lay.bar.y + 20), ChapterInterlude::Target::NextChapter);
  EXPECT_EQ(ChapterInterlude::hitTest(lay, 240, lay.bar.y + 20), ChapterInterlude::Target::Bookmarks);
  EXPECT_EQ(ChapterInterlude::hitTest(lay, 400, lay.bar.y + 20), ChapterInterlude::Target::LastPage);
  EXPECT_EQ(ChapterInterlude::hitTest(lay, 240, 200), ChapterInterlude::Target::None);
}

TEST(ChapterInterlude, StatsAndTitleFormatting) {
  char buf[96];
  ChapterInterlude::formatTimePace(buf, sizeof(buf), 12000UL, 1);
  EXPECT_STREQ(buf, "< 1 MIN");

  ChapterInterlude::formatTimePace(buf, sizeof(buf), 840000UL, 18);
  EXPECT_STREQ(buf, "14 MIN  (1.3 P/MIN)");

  ChapterInterlude::formatPagesRead(buf, sizeof(buf), 1);
  EXPECT_STREQ(buf, "1 PAGE READ");
  ChapterInterlude::formatPagesRead(buf, sizeof(buf), 18);
  EXPECT_STREQ(buf, "18 PAGES READ");

  ChapterInterlude::formatTodayStreak(buf, sizeof(buf), 24, 12);
  EXPECT_STREQ(buf, "24 PAGES  //  12-DAY STREAK");
  ChapterInterlude::formatTodayStreak(buf, sizeof(buf), 1, 0);
  EXPECT_STREQ(buf, "1 PAGE");

  EXPECT_EQ(ChapterInterlude::estimateNextChapterPages(10000, 10, 16000), 16);
  EXPECT_EQ(ChapterInterlude::estimateNextChapterPages(0, 10, 16000), 0);
  EXPECT_EQ(ChapterInterlude::computeBookPercent(0.42f), 42);

  ChapterInterlude::formatNextSubtitle(buf, sizeof(buf), "On the Glacier", 16, 840000UL, 18);
  EXPECT_STREQ(buf, "On the Glacier  (~16 pages, ~12m)");

  ChapterInterlude::formatNextSubtitle(buf, sizeof(buf), "The Pool of Tears", 1, 1000UL, 1);
  EXPECT_STREQ(buf, "The Pool of Tears  (~1 page)");

  EXPECT_EQ(ChapterInterlude::sanitizeSingleLine("Chapter IV.\n   The Rabbit\tSends "), "Chapter IV. The Rabbit Sends");
}

}  // namespace
