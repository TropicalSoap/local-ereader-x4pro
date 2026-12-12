#include <gtest/gtest.h>

#include "util/WatchdogFeedBudget.h"

TEST(WatchdogFeedBudgetTest, NormalShortWaitsAlwaysFeed) {
  WatchdogFeedBudget budget;
  // A 5 s panel refresh is ten 500 ms slices: every one feeds the watchdog.
  for (int i = 0; i < 10; ++i) {
    EXPECT_TRUE(budget.mayFeedAfterSlice(500));
  }
  EXPECT_FALSE(budget.justExceeded());
}

TEST(WatchdogFeedBudgetTest, FeedsUpToTheCapThenStops) {
  WatchdogFeedBudget budget;
  int fed = 0;
  while (budget.mayFeedAfterSlice(500)) ++fed;
  EXPECT_EQ(fed, 60);  // 60 x 500 ms = 30 s
  EXPECT_FALSE(budget.mayFeedAfterSlice(500));
  EXPECT_FALSE(budget.mayFeedAfterSlice(500));
}

TEST(WatchdogFeedBudgetTest, ReportsTheCapOnlyOnce) {
  WatchdogFeedBudget budget(1000);
  EXPECT_TRUE(budget.mayFeedAfterSlice(500));
  EXPECT_TRUE(budget.mayFeedAfterSlice(500));
  EXPECT_FALSE(budget.justExceeded());
  EXPECT_FALSE(budget.mayFeedAfterSlice(500));
  EXPECT_TRUE(budget.justExceeded());
  EXPECT_FALSE(budget.justExceeded());
}

TEST(WatchdogFeedBudgetTest, EachWaitStartsWithAFreshBudget) {
  WatchdogFeedBudget first(500);
  EXPECT_TRUE(first.mayFeedAfterSlice(500));
  EXPECT_FALSE(first.mayFeedAfterSlice(500));
  WatchdogFeedBudget second(500);
  EXPECT_TRUE(second.mayFeedAfterSlice(500));
}
