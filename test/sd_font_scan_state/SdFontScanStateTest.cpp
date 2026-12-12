#include <gtest/gtest.h>

#include "SdFontScanState.h"

namespace {

// Boot with a saved SD font: only that family is scanned, the full list is owed.
struct AfterBoot : SdFontScanState {
  AfterBoot() { markFullScanPending(); }
};

TEST(SdFontScanState, FirstBookOpenWithLoadedFontNeitherScansNorReloads) {
  AfterBoot s;
  const auto plan = s.takeForReader(/*wantedFamilyKnown=*/true);
  EXPECT_FALSE(plan.rescan);
  EXPECT_FALSE(plan.changed);
  EXPECT_TRUE(s.fullScanPending()) << "the list scan is still owed to Settings / the web UI";
}

TEST(SdFontScanState, ListScansOnceThenStaysQuiet) {
  AfterBoot s;
  EXPECT_TRUE(s.takeForList());
  EXPECT_FALSE(s.takeForList());
  EXPECT_FALSE(s.fullScanPending());
}

TEST(SdFontScanState, BookOpenAfterListIsQuiet) {
  AfterBoot s;
  ASSERT_TRUE(s.takeForList());
  const auto plan = s.takeForReader(true);
  EXPECT_FALSE(plan.rescan);
  EXPECT_FALSE(plan.changed);
}

TEST(SdFontScanState, WebUploadOrDeleteRescansAndReloadsAtNextBookOpen) {
  SdFontScanState s;
  s.markChanged();
  const auto plan = s.takeForReader(true);
  EXPECT_TRUE(plan.rescan);
  EXPECT_TRUE(plan.changed);
  EXPECT_FALSE(s.takeForReader(true).rescan) << "one change, one rescan";
}

TEST(SdFontScanState, WebChangeShowsInTheListWithoutAReader) {
  SdFontScanState s;
  s.markChanged();
  EXPECT_TRUE(s.takeForList());
  EXPECT_FALSE(s.takeForList());
}

TEST(SdFontScanState, WebChangeOnTopOfPendingScanIsStillAChange) {
  AfterBoot s;
  s.markChanged();
  const auto plan = s.takeForReader(true);
  EXPECT_TRUE(plan.rescan);
  EXPECT_TRUE(plan.changed);
  EXPECT_FALSE(s.fullScanPending()) << "the rescan covered the pending full scan";
}

TEST(SdFontScanState, UnknownFamilyRescansButIsNotAReloadByItself) {
  AfterBoot s;
  const auto plan = s.takeForReader(/*wantedFamilyKnown=*/false);
  EXPECT_TRUE(plan.rescan);
  EXPECT_FALSE(plan.changed);
  EXPECT_FALSE(s.fullScanPending());
}

TEST(SdFontScanState, NoSavedFontBootStillOwesTheListScan) {
  AfterBoot s;
  EXPECT_TRUE(s.takeForList());
}

}  // namespace
