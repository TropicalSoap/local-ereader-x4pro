#include <gtest/gtest.h>

#include <map>
#include <set>
#include <string>

#include "util/BookMovePlan.h"

using BookMovePlan::CardState;
using BookMovePlan::Journal;

namespace {

const Journal kMove{"/Books/a.epub", "/read/a.epub", "/.crosspoint/epub_1", "/.crosspoint/epub_2"};

CardState state(bool src, bool dst, bool oldCache, bool newCache) { return {src, dst, oldCache, newCache}; }

}  // namespace

TEST(BookMovePlanTest, JournalRoundTrips) {
  Journal got;
  ASSERT_TRUE(BookMovePlan::decode(BookMovePlan::encode(kMove), got));
  EXPECT_EQ(got.src, kMove.src);
  EXPECT_EQ(got.dst, kMove.dst);
  EXPECT_EQ(got.oldCache, kMove.oldCache);
  EXPECT_EQ(got.newCache, kMove.newCache);
}

TEST(BookMovePlanTest, JournalWithoutCacheRoundTrips) {
  Journal got;
  ASSERT_TRUE(BookMovePlan::decode(BookMovePlan::encode({"/a.epub", "/Books/a.epub", "", ""}), got));
  EXPECT_TRUE(got.oldCache.empty());
  EXPECT_TRUE(got.newCache.empty());
}

// A journal cut short while it was being written must not drive a recovery.
TEST(BookMovePlanTest, EveryTornJournalIsRejected) {
  const std::string full = BookMovePlan::encode(kMove);
  for (size_t n = 0; n < full.size(); ++n) {
    Journal got;
    EXPECT_FALSE(BookMovePlan::decode(full.substr(0, n), got)) << "accepted a journal cut at byte " << n;
  }
}

TEST(BookMovePlanTest, GarbageAndHalfCachePairsAreRejected) {
  Journal got;
  EXPECT_FALSE(BookMovePlan::decode("hello\n", got));
  EXPECT_FALSE(BookMovePlan::decode(BookMovePlan::encode({"/a.epub", "/b.epub", "/.crosspoint/epub_1", ""}), got));
  EXPECT_FALSE(BookMovePlan::decode(BookMovePlan::encode({"/a.epub", "/a.epub", "", ""}), got));
  EXPECT_FALSE(BookMovePlan::decode(BookMovePlan::encode({"", "/b.epub", "", ""}), got));
}

// Review finding 10: the cut the review describes, book renamed but its cache not.
TEST(BookMovePlanTest, CutBetweenRenamesFinishesTheCacheRename) {
  const auto p = BookMovePlan::plan(state(false, true, true, false));
  EXPECT_TRUE(p.bookMoved);
  EXPECT_TRUE(p.renameCacheForward);
  EXPECT_FALSE(p.renameCacheBack);
}

TEST(BookMovePlanTest, CutAfterBothRenamesOnlyRedoesTheRemap) {
  const auto p = BookMovePlan::plan(state(false, true, false, true));
  EXPECT_TRUE(p.bookMoved);
  EXPECT_FALSE(p.renameCacheForward);
  EXPECT_FALSE(p.renameCacheBack);
}

TEST(BookMovePlanTest, CutBeforeTheBookRenameChangesNothing) {
  const auto p = BookMovePlan::plan(state(true, false, true, false));
  EXPECT_FALSE(p.bookMoved);
  EXPECT_FALSE(p.renameCacheForward);
  EXPECT_FALSE(p.renameCacheBack);
}

TEST(BookMovePlanTest, CacheMovedWithoutTheBookIsMovedBack) {
  const auto p = BookMovePlan::plan(state(true, false, false, true));
  EXPECT_FALSE(p.bookMoved);
  EXPECT_TRUE(p.renameCacheBack);
}

// Never clobber a cache folder that is already there under the target name.
TEST(BookMovePlanTest, BothCachesPresentRenamesNeither) {
  EXPECT_FALSE(BookMovePlan::plan(state(false, true, true, true)).renameCacheForward);
  EXPECT_FALSE(BookMovePlan::plan(state(true, false, true, true)).renameCacheBack);
}

// Book at both paths (or neither): the move cannot be read off the card, so
// leave every file where it is.
TEST(BookMovePlanTest, AmbiguousCardIsLeftAlone) {
  for (const auto s : {state(true, true, true, false), state(true, true, false, true), state(false, false, true, false),
                       state(false, false, false, true)}) {
    const auto p = BookMovePlan::plan(s);
    EXPECT_FALSE(p.bookMoved);
    EXPECT_FALSE(p.renameCacheForward);
    EXPECT_FALSE(p.renameCacheBack);
  }
}

// A tiny fake card: each folder maps to its content ("the reading position").
// Renames can be told to fail so the rollback path is exercised.
namespace {

struct FakeCard {
  std::map<std::string, std::string> dirs;
  std::set<std::string> failRenameTo;  // renames whose target is in this set fail
  bool exists(const std::string& p) const { return dirs.count(p) != 0; }
  bool rename(const std::string& a, const std::string& b) {
    if (failRenameTo.count(b) || !exists(a) || exists(b)) return false;
    dirs[b] = dirs[a];
    dirs.erase(a);
    return true;
  }
  bool removeDir(const std::string& p) { return dirs.erase(p) != 0; }
};

}  // namespace

TEST(BookMoveInstallCacheTest, NoExistingDestinationJustRenames) {
  FakeCard card;
  card.dirs["/c/old"] = "page 40";
  ASSERT_TRUE(BookMovePlan::installCache(card, "/c/old", "/c/new"));
  EXPECT_EQ(card.dirs["/c/new"], "page 40");
  EXPECT_FALSE(card.exists("/c/old"));
}

TEST(BookMoveInstallCacheTest, ExistingDestinationIsReplacedAndAsideRemoved) {
  FakeCard card;
  card.dirs["/c/old"] = "page 40";
  card.dirs["/c/new"] = "stale";
  ASSERT_TRUE(BookMovePlan::installCache(card, "/c/old", "/c/new"));
  EXPECT_EQ(card.dirs["/c/new"], "page 40");
  EXPECT_FALSE(card.exists("/c/new.old"));
  EXPECT_FALSE(card.exists("/c/old"));
}

TEST(BookMoveInstallCacheTest, FailedInstallRestoresDestinationAndKeepsSource) {
  FakeCard card;
  card.dirs["/c/old"] = "page 40";
  card.dirs["/c/new"] = "page 7";
  // The install rename fails once; the roll-back rename (aside -> new) must still work.
  struct FailOnce : FakeCard {
    bool failed = false;
    bool rename(const std::string& a, const std::string& b) {
      if (!failed && a == "/c/old") {
        failed = true;
        return false;
      }
      return FakeCard::rename(a, b);
    }
  } c;
  c.dirs = card.dirs;
  EXPECT_FALSE(BookMovePlan::installCache(c, "/c/old", "/c/new"));
  EXPECT_EQ(c.dirs["/c/new"], "page 7");   // the destination cache survived
  EXPECT_EQ(c.dirs["/c/old"], "page 40");  // so did the source cache and its reading position
  EXPECT_FALSE(c.exists("/c/new.old"));
}

TEST(BookMoveInstallCacheTest, FailedAsideLeavesBothCachesUntouched) {
  FakeCard card;
  card.dirs["/c/old"] = "page 40";
  card.dirs["/c/new"] = "page 7";
  card.failRenameTo.insert("/c/new.old");
  EXPECT_FALSE(BookMovePlan::installCache(card, "/c/old", "/c/new"));
  EXPECT_EQ(card.dirs["/c/new"], "page 7");
  EXPECT_EQ(card.dirs["/c/old"], "page 40");
}

TEST(BookMoveInstallCacheTest, LeftoverAsideFromAnEarlierCutDoesNotBlock) {
  FakeCard card;
  card.dirs["/c/old"] = "page 40";
  card.dirs["/c/new"] = "page 7";
  card.dirs["/c/new.old"] = "junk";
  ASSERT_TRUE(BookMovePlan::installCache(card, "/c/old", "/c/new"));
  EXPECT_EQ(card.dirs["/c/new"], "page 40");
  EXPECT_FALSE(card.exists("/c/new.old"));
}

TEST(BookMoveInstallCacheTest, BootRecoveryDropsAsideWhenCacheIsInPlace) {
  FakeCard card;
  card.dirs["/c/new"] = "page 40";
  card.dirs["/c/new.old"] = "page 7";
  BookMovePlan::settleAsideCache(card, "/c/new");
  EXPECT_EQ(card.dirs["/c/new"], "page 40");
  EXPECT_FALSE(card.exists("/c/new.old"));
}

TEST(BookMoveInstallCacheTest, BootRecoveryRestoresAsideWhenCacheIsMissing) {
  FakeCard card;
  card.dirs["/c/new.old"] = "page 7";
  BookMovePlan::settleAsideCache(card, "/c/new");
  EXPECT_EQ(card.dirs["/c/new"], "page 7");
  EXPECT_FALSE(card.exists("/c/new.old"));
}
