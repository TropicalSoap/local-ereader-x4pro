#include <gtest/gtest.h>

#include <vector>

#include "RecentProgressPolicy.h"

namespace {

TEST(RecentProgressPolicy, UnchangedNeverSaves) {
  EXPECT_FALSE(recentProgressNeedsSaveNow(0, 0));
  EXPECT_FALSE(recentProgressNeedsSaveNow(42, 42));
  EXPECT_FALSE(recentProgressNeedsSaveNow(100, 100));
}

TEST(RecentProgressPolicy, SmallStepsWaitForTheFlush) {
  for (int p = 1; p < kRecentProgressStep; ++p) {
    EXPECT_FALSE(recentProgressNeedsSaveNow(40, 40 + p)) << p;
    EXPECT_FALSE(recentProgressNeedsSaveNow(40, 40 - p)) << p;
  }
}

TEST(RecentProgressPolicy, AFullStepSavesEitherWay) {
  EXPECT_TRUE(recentProgressNeedsSaveNow(40, 40 + kRecentProgressStep));
  EXPECT_TRUE(recentProgressNeedsSaveNow(40, 40 - kRecentProgressStep));
  EXPECT_TRUE(recentProgressNeedsSaveNow(0, 63));
}

TEST(RecentProgressPolicy, FinishingAndUnfinishingSaveAtOnce) {
  EXPECT_TRUE(recentProgressNeedsSaveNow(99, 100));
  EXPECT_TRUE(recentProgressNeedsSaveNow(100, 99));
}

// A book read page by page from 0 to 100: saves at most every step, and the
// last save is the finish.
TEST(RecentProgressPolicy, ReadingThroughSavesAboutOncePerStep) {
  int saved = 0, saves = 0;
  for (int p = 1; p <= 100; ++p) {
    if (recentProgressNeedsSaveNow(saved, p)) {
      saved = p;
      ++saves;
    }
  }
  EXPECT_EQ(saved, 100);
  EXPECT_EQ(saves, 100 / kRecentProgressStep);
}

// What RecentBook carries for the save bookkeeping (RecentBooksStore.h), without its JSON and SD dependencies.
struct FakeBook {
  int progressPercent = 0;
  mutable int savedPercent = 0;
  mutable int serializedPercent = -1;
};

// A save as the store does it: toJson notes what it wrote, the write result decides whether it counts.
bool fakeSave(const std::vector<FakeBook>& books, const bool writeSucceeds) {
  for (const auto& b : books) b.serializedPercent = b.progressPercent;
  recentProgressAfterWrite(books, writeSucceeds);
  return writeSucceeds;
}

bool flushWouldSave(const std::vector<FakeBook>& books) {
  for (const auto& b : books)
    if (b.progressPercent != b.savedPercent) return true;
  return false;
}

TEST(RecentProgressWrite, SuccessfulSaveMarksThePercentSaved) {
  std::vector<FakeBook> books{{40, 30, -1}, {7, 7, -1}};
  ASSERT_TRUE(flushWouldSave(books));
  EXPECT_TRUE(fakeSave(books, true));
  EXPECT_EQ(books[0].savedPercent, 40);
  EXPECT_EQ(books[1].savedPercent, 7);
  EXPECT_FALSE(flushWouldSave(books));
}

TEST(RecentProgressWrite, FailedSaveLeavesTheFlushAndTheStepRuleSomethingToRetry) {
  std::vector<FakeBook> books{{40, 30, -1}};
  EXPECT_FALSE(fakeSave(books, false));
  EXPECT_EQ(books[0].savedPercent, 30) << "a failed write must not look saved";
  EXPECT_TRUE(flushWouldSave(books)) << "flushProgress() must try again";
  EXPECT_TRUE(recentProgressNeedsSaveNow(books[0].savedPercent, 40)) << "setProgress() must too";
  EXPECT_TRUE(fakeSave(books, true));
  EXPECT_EQ(books[0].savedPercent, 40);
  EXPECT_FALSE(flushWouldSave(books));
}

TEST(RecentProgressWrite, ABookNotInTheWriteKeepsItsSavedPercent) {
  std::vector<FakeBook> books{{55, 50, -1}};  // added after the serialization: nothing noted for it
  recentProgressAfterWrite(books, true);
  EXPECT_EQ(books[0].savedPercent, 50);
}

TEST(RecentProgressWrite, NothingStaysPendingAfterAWrite) {
  std::vector<FakeBook> books{{40, 30, -1}};
  fakeSave(books, false);
  EXPECT_EQ(books[0].serializedPercent, -1);
  recentProgressAfterWrite(books, true);
  EXPECT_EQ(books[0].savedPercent, 30) << "a stale note from a failed write must not be applied later";
}

}  // namespace
