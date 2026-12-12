#include <gtest/gtest.h>

#include <map>
#include <string>

#include "BookStatus.h"

namespace {

using BookStatus::Status;

struct PowerCut {};

class MemFs : public GoalVault::Fs {
 public:
  std::map<std::string, std::string> files;
  int cutAfter = -1;
  bool tornWrite = false;
  int ops = 0;
  bool exists(const std::string& p) override { return files.count(p) != 0; }
  bool read(const std::string& p, std::string& out, size_t maxBytes) override {
    auto it = files.find(p);
    if (it == files.end() || it->second.size() > maxBytes) return false;
    out = it->second;
    return true;
  }
  bool write(const std::string& p, std::string_view d) override {
    if (tick()) {
      if (tornWrite) files[p] = std::string(d.substr(0, d.size() / 2));
      throw PowerCut();
    }
    files[p] = std::string(d);
    return true;
  }
  bool rename(const std::string& a, const std::string& b) override {
    if (tick()) throw PowerCut();
    auto it = files.find(a);
    if (it == files.end()) return false;
    files[b] = it->second;
    files.erase(a);
    return true;
  }
  bool remove(const std::string& p) override {
    if (tick()) throw PowerCut();
    files.erase(p);
    return true;
  }

 private:
  bool tick() { return cutAfter >= 0 && ops++ >= cutAfter; }
};

TEST(BookStatus, Classify) {
  EXPECT_EQ(BookStatus::classify(false, 0, false), Status::Unread);
  EXPECT_EQ(BookStatus::classify(true, 0, false), Status::Unread);
  EXPECT_EQ(BookStatus::classify(true, 1, false), Status::Reading);
  EXPECT_EQ(BookStatus::classify(true, 98, false), Status::Reading);
  EXPECT_EQ(BookStatus::classify(true, 99, false), Status::Finished);
  EXPECT_EQ(BookStatus::classify(true, 100, false), Status::Finished);
  EXPECT_EQ(BookStatus::classify(true, 0, true), Status::Finished);
  EXPECT_EQ(BookStatus::classify(false, 0, true), Status::Finished);
}

TEST(BookStatus, NeverOpenedIsUnread) {
  BookStatus::Store s;
  EXPECT_EQ(s.statusOf("/Books/new.epub"), Status::Unread);
  EXPECT_EQ(s.find("/Books/new.epub"), nullptr);
}

TEST(BookStatus, CloseUpdatesAndFinishedSticks) {
  BookStatus::Store s;
  EXPECT_TRUE(s.noteClose("/a.epub", 40));
  EXPECT_EQ(s.statusOf("/a.epub"), Status::Reading);
  EXPECT_FALSE(s.noteClose("/a.epub", 40));
  EXPECT_TRUE(s.noteClose("/a.epub", 99));
  EXPECT_EQ(s.statusOf("/a.epub"), Status::Finished);
  EXPECT_TRUE(s.noteClose("/a.epub", 3));
  EXPECT_EQ(s.statusOf("/a.epub"), Status::Finished);
  EXPECT_EQ(s.find("/a.epub")->percent, 3);
  EXPECT_TRUE(s.noteClose("/b.epub", 150));
  EXPECT_EQ(s.find("/b.epub")->percent, 100);
  EXPECT_TRUE(s.noteClose("/c.epub", -5));
  EXPECT_EQ(s.statusOf("/c.epub"), Status::Unread);
  EXPECT_TRUE(s.noteClose("/d.epub", 10, true));
  EXPECT_EQ(s.statusOf("/d.epub"), Status::Finished);
}

TEST(BookStatus, MoveAndRemove) {
  BookStatus::Store s;
  s.noteClose("/Books/a.epub", 55);
  EXPECT_TRUE(s.noteMove("/Books/a.epub", "/Read/a.epub"));
  EXPECT_EQ(s.find("/Books/a.epub"), nullptr);
  EXPECT_EQ(s.statusOf("/Read/a.epub"), Status::Reading);
  EXPECT_FALSE(s.noteMove("/nope.epub", "/x.epub"));
  EXPECT_TRUE(s.noteRemove("/Read/a.epub"));
  EXPECT_FALSE(s.noteRemove("/Read/a.epub"));
  EXPECT_EQ(s.size(), 0u);
}

TEST(BookStatus, RoundTripStaysSorted) {
  BookStatus::Store s;
  for (int i = 0; i < 300; ++i) s.noteClose("/Books/" + std::to_string(i) + ".epub", i % 101, i % 7 == 0);
  const std::string bytes = s.serialize();
  EXPECT_EQ(bytes.size(), 7u + 300u * 6u + 4u);
  BookStatus::Store t;
  ASSERT_TRUE(t.parse(bytes));
  EXPECT_EQ(t.size(), 300u);
  for (int i = 0; i < 300; ++i) {
    const std::string p = "/Books/" + std::to_string(i) + ".epub";
    EXPECT_EQ(t.statusOf(p), s.statusOf(p)) << p;
  }
  EXPECT_EQ(t.serialize(), bytes);
}

TEST(BookStatus, CorruptOrTruncatedFilesAreRejected) {
  BookStatus::Store s;
  s.noteClose("/a.epub", 40);
  s.noteClose("/b.epub", 99);
  const std::string good = s.serialize();
  BookStatus::Store t;
  EXPECT_FALSE(t.parse(""));
  EXPECT_FALSE(t.parse("BKST"));
  for (size_t n = 0; n < good.size(); ++n) EXPECT_FALSE(t.parse(good.substr(0, n))) << n;
  std::string flipped = good;
  flipped[11] ^= 0x01;
  EXPECT_FALSE(t.parse(flipped));
  EXPECT_EQ(t.size(), 0u);
  std::string wrongVersion = good;
  wrongVersion[4] = 2;
  EXPECT_FALSE(t.parse(wrongVersion));
  EXPECT_FALSE(t.parse(good + "x"));
  EXPECT_TRUE(t.parse(good));
}

TEST(BookStatus, LoadFallsBackToEmptyOnDamage) {
  MemFs fs;
  BookStatus::Store s;
  EXPECT_FALSE(BookStatus::load(fs, s));
  fs.files[BookStatus::kPath] = "garbage";
  s.noteClose("/a.epub", 10);
  EXPECT_FALSE(BookStatus::load(fs, s));
  EXPECT_EQ(s.size(), 0u);
  fs.files[BookStatus::kPath] = std::string(70000, 'x');
  EXPECT_FALSE(BookStatus::load(fs, s));
}

TEST(BookStatus, SaveAndLoad) {
  MemFs fs;
  BookStatus::Store s;
  s.noteClose("/a.epub", 60);
  ASSERT_TRUE(BookStatus::save(fs, s));
  BookStatus::Store t;
  ASSERT_TRUE(BookStatus::load(fs, t));
  EXPECT_EQ(t.statusOf("/a.epub"), Status::Reading);
}

TEST(BookStatus, PowerCutAtEveryStepKeepsOldOrNew) {
  BookStatus::Store before;
  before.noteClose("/a.epub", 10);
  BookStatus::Store after = before;
  after.noteClose("/a.epub", 99);
  for (bool torn : {false, true}) {
    for (int cut = 0; cut < 12; ++cut) {
      MemFs fs;
      fs.files[BookStatus::kPath] = before.serialize();
      fs.cutAfter = cut;
      fs.tornWrite = torn;
      try {
        BookStatus::save(fs, after);
      } catch (const PowerCut&) {
      }
      fs.cutAfter = -1;
      BookStatus::Store loaded;
      ASSERT_TRUE(BookStatus::load(fs, loaded)) << cut << " " << torn;
      const auto st = loaded.statusOf("/a.epub");
      EXPECT_TRUE(st == Status::Reading || st == Status::Finished);
    }
  }
}

// --- Library shelves ---------------------------------------------------------

using BookStatus::Filter;

TEST(LibraryFilter, ShelvesPartitionEveryStatus) {
  for (const Status s : {Status::Unread, Status::Reading, Status::Finished}) {
    EXPECT_TRUE(BookStatus::matches(Filter::All, s));
    int shelves = 0;
    for (const Filter f : {Filter::Reading, Filter::Unread, Filter::Finished}) shelves += BookStatus::matches(f, s);
    EXPECT_EQ(shelves, 1);
  }
}

TEST(LibraryFilter, FilterOrderSplitsLibraryAndKeepsSortOrder) {
  BookStatus::Store store;
  store.noteClose("/b/reading.epub", 40);
  store.noteClose("/b/done.epub", 100);
  store.noteClose("/b/opened-zero.epub", 0);
  store.noteClose("/b/marked.epub", 12, true);
  // As the Title sort would list them; "fresh" was never opened.
  const std::vector<std::string> order = {"/b/done.epub", "/b/fresh.epub", "/b/marked.epub", "/b/opened-zero.epub",
                                          "/b/reading.epub"};
  EXPECT_EQ(BookStatus::filterOrder(order, store, Filter::All), (std::vector<uint16_t>{0, 1, 2, 3, 4}));
  EXPECT_EQ(BookStatus::filterOrder(order, store, Filter::Reading), (std::vector<uint16_t>{4}));
  EXPECT_EQ(BookStatus::filterOrder(order, store, Filter::Unread), (std::vector<uint16_t>{1, 3}));
  EXPECT_EQ(BookStatus::filterOrder(order, store, Filter::Finished), (std::vector<uint16_t>{0, 2}));
  const size_t split = BookStatus::filterOrder(order, store, Filter::Reading).size() +
                       BookStatus::filterOrder(order, store, Filter::Unread).size() +
                       BookStatus::filterOrder(order, store, Filter::Finished).size();
  EXPECT_EQ(split, order.size());
}

TEST(LibraryFilter, SortChangeReordersButShelfKeepsSameBooks) {
  BookStatus::Store store;
  store.noteClose("/b/a.epub", 30);
  store.noteClose("/b/c.epub", 70);
  const std::vector<std::string> az = {"/b/a.epub", "/b/b.epub", "/b/c.epub"};
  const std::vector<std::string> za = {"/b/c.epub", "/b/b.epub", "/b/a.epub"};
  const auto r1 = BookStatus::filterOrder(az, store, Filter::Reading);
  const auto r2 = BookStatus::filterOrder(za, store, Filter::Reading);
  ASSERT_EQ(r1.size(), 2u);
  ASSERT_EQ(r2.size(), 2u);
  EXPECT_EQ(az[r1[0]], "/b/a.epub");
  EXPECT_EQ(az[r1[1]], "/b/c.epub");
  EXPECT_EQ(za[r2[0]], "/b/c.epub");
  EXPECT_EQ(za[r2[1]], "/b/a.epub");
}

TEST(LibraryFilter, EmptyShelvesAreEmptyNotErrors) {
  BookStatus::Store empty;
  EXPECT_TRUE(BookStatus::filterOrder({}, empty, Filter::All).empty());
  const std::vector<std::string> fresh = {"/b/x.epub", "/b/y.epub"};
  EXPECT_TRUE(BookStatus::filterOrder(fresh, empty, Filter::Reading).empty());
  EXPECT_TRUE(BookStatus::filterOrder(fresh, empty, Filter::Finished).empty());
  EXPECT_EQ(BookStatus::filterOrder(fresh, empty, Filter::Unread).size(), 2u);
}

TEST(LibrarySort, HoldCyclesAllSixOrdersAndWraps) {
  BookStatus::Sort s{0, true};
  const char* expected[] = {"SORT NEWEST",     "SORT OLDEST",     "SORT TITLE A-Z", "SORT TITLE Z-A",
                            "SORT AUTHOR A-Z", "SORT AUTHOR Z-A", "SORT NEWEST"};
  for (const char* label : expected) {
    EXPECT_STREQ(BookStatus::sortLabel(s), label);
    s = BookStatus::nextSort(s);
  }
}

TEST(LibrarySort, ReversedStartsStillReachEveryKind) {
  // A Title list left Z-A by an older build moves on to Author, never sticks.
  BookStatus::Sort s{1, true};
  s = BookStatus::nextSort(s);
  EXPECT_EQ(s.kind, 2);
  EXPECT_FALSE(s.descending);
  BookStatus::Sort r{0, false};
  r = BookStatus::nextSort(r);
  EXPECT_EQ(r.kind, 1);
  EXPECT_FALSE(r.descending);
}

}  // namespace
