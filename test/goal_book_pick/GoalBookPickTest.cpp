#include <gtest/gtest.h>

#include "GoalBookPick.h"

TEST(GoalBookPick, RecentsFirst) {
  const GoalBookPick::PathTitle recents[] = {{"/a", "A"}, {"/b", "B"}};
  const GoalBookPick::PathTitle goals[] = {{"/c", "C"}, {"/a", "A"}};
  GoalBookPick::Candidate out[8];
  const int n = GoalBookPick::collect(out, 8, recents, 2, goals, 2);
  ASSERT_EQ(n, 3);
  EXPECT_STREQ(out[0].path, "/a");
  EXPECT_TRUE(out[0].hasGoal);
  EXPECT_STREQ(out[1].path, "/b");
  EXPECT_FALSE(out[1].hasGoal);
  EXPECT_STREQ(out[2].path, "/c");
  EXPECT_TRUE(out[2].hasGoal);
}

TEST(GoalBookPick, GoalOnlyPathAppended) {
  const GoalBookPick::PathTitle goals[] = {{"/only", "Only"}};
  GoalBookPick::Candidate out[4];
  const int n = GoalBookPick::collect(out, 4, nullptr, 0, goals, 1);
  ASSERT_EQ(n, 1);
  EXPECT_STREQ(out[0].path, "/only");
  EXPECT_STREQ(out[0].title, "Only");
  EXPECT_TRUE(out[0].hasGoal);
}

TEST(GoalBookPick, DuplicatePathKeptOnceFromRecentsWithGoal) {
  const GoalBookPick::PathTitle recents[] = {{"/same", "Recent"}};
  const GoalBookPick::PathTitle goals[] = {{"/same", "GoalTitle"}};
  GoalBookPick::Candidate out[4];
  const int n = GoalBookPick::collect(out, 4, recents, 1, goals, 1);
  ASSERT_EQ(n, 1);
  EXPECT_STREQ(out[0].path, "/same");
  EXPECT_STREQ(out[0].title, "Recent");
  EXPECT_TRUE(out[0].hasGoal);
}

TEST(GoalBookPick, EmptyYieldsZero) {
  GoalBookPick::Candidate out[4];
  EXPECT_EQ(GoalBookPick::collect(out, 4, nullptr, 0, nullptr, 0), 0);
}

TEST(GoalBookPick, CapRespected) {
  const GoalBookPick::PathTitle recents[] = {{"/a", "A"}, {"/b", "B"}, {"/c", "C"}};
  GoalBookPick::Candidate out[2];
  const int n = GoalBookPick::collect(out, 2, recents, 3, nullptr, 0);
  ASSERT_EQ(n, 2);
  EXPECT_STREQ(out[0].path, "/a");
  EXPECT_STREQ(out[1].path, "/b");
}
