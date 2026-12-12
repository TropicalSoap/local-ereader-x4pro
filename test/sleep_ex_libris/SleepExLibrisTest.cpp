#include <gtest/gtest.h>

#include "components/SleepExLibrisLayout.h"

namespace {

SleepExLibrisLayout::Input baseBookInput() {
  SleepExLibrisLayout::Input in;
  in.screenW = 480;
  in.screenH = 800;
  in.headerH = 56;
  in.footerH = 46;
  in.sealR = 36;
  in.kickerH = 16;
  in.titleH = 30;
  in.titleLines = 1;
  in.authorH = 24;
  in.hasAuthor = true;
  in.chapterKickerH = 16;
  in.hasChapterKicker = true;
  in.chapterTitleH = 24;
  in.hasChapterTitle = true;
  in.hasBook = true;
  in.pctH = 28;
  in.barH = 22;
  in.statRowH = 16;
  in.statsCount = 3;
  return in;
}

void expectBookPlanOrdered(const SleepExLibrisLayout::Input& in, const SleepExLibrisLayout::Plan& p) {
  ASSERT_TRUE(p.valid);
  EXPECT_GT(p.cardY, in.headerH);
  EXPECT_LT(p.cardY + p.cardH, p.footerRuleY);
  EXPECT_GE(p.sealCy - p.sealR, p.cardY + 8);
  EXPECT_GT(p.kickerY, p.sealCy + p.sealR);
  EXPECT_GE(p.titleY0, p.kickerY + in.kickerH);

  int titleEnd = p.titleY0 + in.titleH;
  if (p.titleLines >= 2) {
    EXPECT_GE(p.titleY1, p.titleY0 + in.titleH);
    titleEnd = p.titleY1 + in.titleH;
  }

  int topBlockEnd = titleEnd;
  if (p.hasAuthor) {
    EXPECT_GE(p.authorY, titleEnd);
    topBlockEnd = p.authorY + in.authorH;
  }

  EXPECT_GT(p.div1Y, topBlockEnd);
  int midEnd = p.div1Y + 1;
  if (p.hasChapterKicker) {
    EXPECT_GT(p.chapterKickerY, p.div1Y);
    midEnd = p.chapterKickerY + in.chapterKickerH;
  }
  if (p.hasChapterTitle) {
    EXPECT_GE(p.chapterTitleY, midEnd);
    midEnd = p.chapterTitleY + in.chapterTitleH;
  }

  EXPECT_GT(p.pctY, midEnd);
  EXPECT_GE(p.barBoxY, p.pctY + in.pctH);
  EXPECT_LT(p.barBoxY + p.barBoxH, p.div2Y);

  for (int i = 0; i < p.statsCount; ++i) {
    EXPECT_GT(p.statsY[i], p.div2Y);
    EXPECT_LT(p.statsY[i] + in.statRowH, p.cardY + p.cardH);
    if (i > 0) {
      EXPECT_GE(p.statsY[i], p.statsY[i - 1] + in.statRowH);
    }
  }
  EXPECT_GT(p.footerTextY, p.footerRuleY);
  EXPECT_LT(p.footerTextY + in.kickerH, in.screenH);
}

}  // namespace

TEST(SleepExLibrisLayoutTest, StandardBookPlanFitsWithoutOverlap) {
  const auto in = baseBookInput();
  const auto p = SleepExLibrisLayout::computePlan(in);
  expectBookPlanOrdered(in, p);
}

TEST(SleepExLibrisLayoutTest, LongTwoLineTitleFitsWithoutOverlap) {
  auto in = baseBookInput();
  in.titleLines = 2;
  const auto p = SleepExLibrisLayout::computePlan(in);
  expectBookPlanOrdered(in, p);
}

TEST(SleepExLibrisLayoutTest, MissingChapterAndAuthorAndGoalFitsCleanly) {
  auto in = baseBookInput();
  in.hasAuthor = false;
  in.hasChapterKicker = false;
  in.hasChapterTitle = false;
  in.statsCount = 2;
  const auto p = SleepExLibrisLayout::computePlan(in);
  expectBookPlanOrdered(in, p);
}

TEST(SleepExLibrisLayoutTest, NoBookFallbackFitsInsideCard) {
  auto in = baseBookInput();
  in.hasBook = false;
  in.hasChapterKicker = false;
  in.hasChapterTitle = false;
  in.statsCount = 2;
  const auto p = SleepExLibrisLayout::computePlan(in);
  ASSERT_TRUE(p.valid);
  EXPECT_FALSE(p.hasBook);
  EXPECT_FALSE(p.hasChapterKicker);
  EXPECT_FALSE(p.hasChapterTitle);
  EXPECT_GT(p.kickerY, p.sealCy + p.sealR);
  EXPECT_GE(p.titleY0, p.kickerY + in.kickerH);
  EXPECT_GE(p.authorY, p.titleY0 + in.titleH);
  EXPECT_LT(p.authorY + in.authorH, p.div2Y);
  EXPECT_GT(p.statsY[0], p.div2Y);
  EXPECT_LT(p.statsY[1] + in.statRowH, p.cardY + p.cardH);
}

TEST(SleepExLibrisLayoutTest, TinyScreenIsRejectedGracefully) {
  auto in = baseBookInput();
  in.screenW = 120;
  in.screenH = 200;
  const auto p = SleepExLibrisLayout::computePlan(in);
  EXPECT_FALSE(p.valid);
}

TEST(SleepExLibrisLayoutTest, FormattingHelpersProduceCleanCopy) {
  char buf[48];

  SleepExLibrisLayout::formatStreak(0, buf, sizeof(buf));
  EXPECT_STREQ(buf, "0 DAYS");
  SleepExLibrisLayout::formatStreak(1, buf, sizeof(buf));
  EXPECT_STREQ(buf, "1 DAY");
  SleepExLibrisLayout::formatStreak(12, buf, sizeof(buf));
  EXPECT_STREQ(buf, "12 DAYS");

  SleepExLibrisLayout::formatToday(0, buf, sizeof(buf));
  EXPECT_STREQ(buf, "0 PAGES READ");
  SleepExLibrisLayout::formatToday(1, buf, sizeof(buf));
  EXPECT_STREQ(buf, "1 PAGE READ");
  SleepExLibrisLayout::formatToday(18, buf, sizeof(buf));
  EXPECT_STREQ(buf, "18 PAGES READ");

  SleepExLibrisLayout::formatPages(0, 0, buf, sizeof(buf));
  EXPECT_STREQ(buf, "");
  SleepExLibrisLayout::formatPages(114, 270, buf, sizeof(buf));
  EXPECT_STREQ(buf, "114 / 270 PAGES");
  SleepExLibrisLayout::formatPages(300, 270, buf, sizeof(buf));
  EXPECT_STREQ(buf, "270 / 270 PAGES");

  SleepExLibrisLayout::formatGoal(true, true, 0, 0, buf, sizeof(buf));
  EXPECT_STREQ(buf, "COMPLETE");
  SleepExLibrisLayout::formatGoal(false, false, 0, 0, buf, sizeof(buf));
  EXPECT_STREQ(buf, "ACTIVE");
  SleepExLibrisLayout::formatGoal(false, true, 0, 10, buf, sizeof(buf));
  EXPECT_STREQ(buf, "QUOTA MET");
  SleepExLibrisLayout::formatGoal(false, true, 28, 120, buf, sizeof(buf));
  EXPECT_STREQ(buf, "ON TRACK // 28 LEFT");
}
