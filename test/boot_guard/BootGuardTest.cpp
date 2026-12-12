#include <gtest/gtest.h>

#include "BootGuard.h"

TEST(BootGuard, OpeningSwitchesBook) {
  EXPECT_TRUE(BootGuard::openingSwitchesBook("/Books/a.epub", "/Books/b.epub"));
  EXPECT_FALSE(BootGuard::openingSwitchesBook("/Books/a.epub", "/Books/a.epub"));
}

TEST(BootGuard, DeliberateSwitchIsNotCountedAsCrashBoot) {
  // Next book / Recents / file browser pass countUnsettledReopen=false.
  EXPECT_FALSE(BootGuard::shouldCountUnsettledReopen(true, true, false));
  EXPECT_FALSE(BootGuard::shouldCountUnsettledReopen(true, false, false));
  EXPECT_FALSE(BootGuard::shouldCountUnsettledReopen(true, false, true));
  EXPECT_FALSE(BootGuard::shouldCountUnsettledReopen(false, true, true));
}

TEST(BootGuard, RecentsOpenDoesNotCountAsCrashBoot) {
  // RecentBooksActivity::onSelectBook → goToReader(path) uses the default
  // countUnsettledOpen=false, whether the prior book is still in-flight
  // (freshly closed) or the user picks a different path.
  EXPECT_FALSE(BootGuard::shouldCountUnsettledReopen(true, true, false));
  EXPECT_FALSE(BootGuard::shouldCountUnsettledReopen(true, false, false));
  EXPECT_TRUE(BootGuard::openingSwitchesBook("/Books/a.epub", "/Books/b.epub"));
  EXPECT_FALSE(BootGuard::shouldSkipAutoOpenFor("/Books/a.epub", 1, "/Books/b.epub"));
}

TEST(BootGuard, UnsettledReopenOfSameBookCounts) {
  // Silent reboot / sleep-wake of the same book with countUnsettledReopen=true.
  EXPECT_TRUE(BootGuard::shouldCountUnsettledReopen(true, true, true));
}

TEST(BootGuard, SettleOnlyMatchesTheBookStillOpening) {
  EXPECT_TRUE(BootGuard::settleMatchesOpen("/Books/a.epub", "/Books/a.epub"));
  EXPECT_FALSE(BootGuard::settleMatchesOpen("/Books/a.epub", "/Books/b.epub"));
  EXPECT_FALSE(BootGuard::settleMatchesOpen("/Books/a.epub", ""));
  EXPECT_FALSE(BootGuard::settleMatchesOpen("", "/Books/a.epub"));
}

TEST(BootGuard, SkipOnlyGuardedBookAtLimit) {
  EXPECT_TRUE(BootGuard::shouldSkipAutoOpenFor("/Books/a.epub", BootGuard::LIMIT, "/Books/a.epub"));
  EXPECT_FALSE(BootGuard::shouldSkipAutoOpenFor("/Books/a.epub", BootGuard::LIMIT, "/Books/b.epub"));
  EXPECT_FALSE(BootGuard::shouldSkipAutoOpenFor("/Books/a.epub", BootGuard::LIMIT - 1, "/Books/a.epub"));
  EXPECT_FALSE(BootGuard::shouldSkipAutoOpenFor("", BootGuard::LIMIT, "/Books/a.epub"));
}
