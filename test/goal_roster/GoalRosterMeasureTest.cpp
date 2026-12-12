#include <gtest/gtest.h>

#include "GoalRoster.h"

namespace {

GoalRoster::Chrome orbitChrome() {
  GoalRoster::Chrome c;
  c.topPadding = 5;
  c.headerHeight = 84;
  c.verticalSpacing = 16;
  c.listWithSubtitleRowHeight = 60;
  c.listRowGap = 2;
  c.listRowHeight = 40;
  c.menuRowHeight = 56;
  c.buttonHintsHeight = 40;
  c.heatmapCap = 222;
  return c;
}

}  // namespace

TEST(GoalRosterMeasure, SetGoalClearsTheBottomEdge) {
  const auto chrome = orbitChrome();
  const auto lay = GoalRoster::measure(chrome, 800, 5, 0);
  const int buttonBottom = lay.addGoalY + chrome.menuRowHeight;
  EXPECT_EQ(buttonBottom, 800 - chrome.buttonHintsHeight - chrome.verticalSpacing);
}

TEST(GoalRosterMeasure, OrbitPageKeepsHeatmapAndFiveRows) {
  const auto lay = GoalRoster::measure(orbitChrome(), 800, 5, 0);
  EXPECT_EQ(lay.visible, 5);
  EXPECT_EQ(lay.windowStart, 0);
  EXPECT_EQ(lay.rowH, 60);
  EXPECT_EQ(lay.heatMaxH, 222);
}

TEST(GoalRosterMeasure, PortraitTenGoalsFitsOneLine) {
  const auto lay = GoalRoster::measure(orbitChrome(), 800, 10, 0);
  EXPECT_EQ(lay.visible, 10);
  EXPECT_EQ(lay.windowStart, 0);
  EXPECT_EQ(lay.rowH, 40);
}

TEST(GoalRosterMeasure, LandscapeTenGoalsPagesFromSelected) {
  const auto at0 = GoalRoster::measure(orbitChrome(), 480, 10, 0);
  EXPECT_LT(at0.visible, 10);
  EXPECT_EQ(at0.windowStart, 0);
  EXPECT_EQ(at0.rowH, 40);

  const auto at9 = GoalRoster::measure(orbitChrome(), 480, 10, 9);
  EXPECT_EQ(at9.visible, at0.visible);
  EXPECT_EQ(at9.rowH, 40);
  EXPECT_GT(at9.windowStart, 0);
  EXPECT_EQ(at9.windowStart, 10 - at9.visible);
}

TEST(GoalRosterMeasure, EmptyListGivesHeatmapTheCap) {
  const auto lay = GoalRoster::measure(orbitChrome(), 800, 0, 0);
  EXPECT_EQ(lay.visible, 0);
  EXPECT_EQ(lay.heatMaxH, 222);
}

TEST(GoalRosterMeasure, ShortPageYieldsHeatmapKeepsFive) {
  const auto lay = GoalRoster::measure(orbitChrome(), 780, 5, 0);
  EXPECT_LT(lay.heatMaxH, 222);
  EXPECT_EQ(lay.visible, 5);
}

TEST(GoalRosterMeasure, ShorterPageFallsBackToOneLineRows) {
  const auto lay = GoalRoster::measure(orbitChrome(), 500, 5, 0);
  EXPECT_EQ(lay.rowH, 40);
  EXPECT_EQ(lay.visible, 5);
}
