#include <gtest/gtest.h>

#include <cmath>
#include <map>
#include <string>

#include "GoalVault.h"

namespace {

using namespace GoalVault;

struct PowerCut {};

// In-memory SD card that can lose power after a given number of operations.
class MemFs : public Fs {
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

const std::string kId = "0123456789abcdef0123456789abcdef";

DayLine day(int64_t d, const char* by, int pages, bool done = true, uint64_t n = 0, uint64_t upd = 0) {
  DayLine l;
  l.day = d;
  l.by = by;
  l.pages = pages;
  l.done = done;
  l.n = n;
  l.upd = upd;
  return l;
}

ChunkLine chunk(int64_t d, double start, double target, int remDays, uint64_t n, bool done = false) {
  ChunkLine c;
  c.id = kId;
  c.day = d;
  c.startPct = start;
  c.targetPct = target;
  c.pages = 10;
  c.chars = 10000;
  c.remDays = remDays;
  c.done = done;
  c.n = n;
  c.by = "rdr-00000001";
  return c;
}

TEST(GoalVault, ThousandCharsMakeAPage) {
  EXPECT_EQ(pagesForChars(0), 0u);
  EXPECT_EQ(pagesForChars(1), 1u);
  EXPECT_EQ(pagesForChars(1000), 1u);
  EXPECT_EQ(pagesForChars(1001), 2u);
  EXPECT_EQ(pagesForChars(250000), 250u);
}

TEST(GoalVault, EpochDays) {
  EXPECT_EQ(epochDayFromYmd(19700101), 0);
  EXPECT_EQ(epochDayFromYmd(20000301), 11017);
  EXPECT_EQ(epochDayFromYmd(20261211), 20798);
  EXPECT_EQ(epochDayFromYmd(20240229), 19782);
  EXPECT_FALSE(epochDayFromYmd(20230229));
  EXPECT_FALSE(epochDayFromYmd(20261301));
  EXPECT_FALSE(epochDayFromYmd(20261200));
  EXPECT_FALSE(epochDayFromYmd(19691231));
  EXPECT_FALSE(epochDayFromYmd(0));
}

TEST(GoalVault, DayLineMatchesTheAppFormat) {
  std::string out;
  ASSERT_TRUE(formatDayLine(day(20798, "rdr-0000abcd", 12, true, 3, 99), out));
  EXPECT_EQ(out, R"({"v":1,"day":20798,"by":"rdr-0000abcd","pages":12,"done":true,"upd":99,"n":3})");
  auto back = parseDayLine(out);
  ASSERT_TRUE(back);
  EXPECT_EQ(back->day, 20798);
  EXPECT_EQ(back->by, "rdr-0000abcd");
  EXPECT_EQ(back->pages, 12);
  EXPECT_TRUE(back->done);
  EXPECT_EQ(back->n, 3u);
  // The app's defaults: missing pages/done/upd/n are fine; unknown keys are ignored.
  auto app = parseDayLine(R"({"v":1,"day":5,"by":"phone-1","extra":"x"})");
  ASSERT_TRUE(app);
  EXPECT_EQ(app->pages, 0);
  EXPECT_FALSE(app->done);
}

TEST(GoalVault, ChunkLineRoundTrips) {
  std::string out;
  ASSERT_TRUE(formatChunkLine(chunk(20798, 0.123456, 0.2, 7, 4), out));
  EXPECT_EQ(out.rfind(R"({"v":1,"id":")", 0), 0u);
  auto back = parseChunkLine(out);
  ASSERT_TRUE(back);
  EXPECT_NEAR(back->startPct, 0.1235, 1e-6);  // 4 decimals; float JSON on some builds
  EXPECT_NEAR(back->targetPct, 0.2, 1e-6);
  EXPECT_EQ(back->remDays, 7);
  EXPECT_EQ(back->by, "rdr-00000001");
}

TEST(GoalVault, MalformedLinesAreRejected) {
  EXPECT_FALSE(parseDayLine(""));
  EXPECT_FALSE(parseDayLine("{"));
  EXPECT_FALSE(parseDayLine("[1,2]"));
  EXPECT_FALSE(parseDayLine(R"({"day":5,"by":"x"})"));          // no version
  EXPECT_FALSE(parseDayLine(R"({"v":2,"day":5,"by":"x"})"));    // future version
  EXPECT_FALSE(parseDayLine(R"({"v":1,"day":-1,"by":"x"})"));   // before 1970
  EXPECT_FALSE(parseDayLine(R"({"v":1,"day":5,"by":""})"));     // no device
  EXPECT_FALSE(parseDayLine(R"({"v":1,"day":"5","by":"x"})"));  // day as text
  EXPECT_FALSE(parseChunkLine(R"({"v":1,"id":"ABC","day":1,"startPct":0,"targetPct":0.1})"));
  EXPECT_FALSE(
      parseChunkLine(R"({"v":1,"id":"0123456789abcdef0123456789abcdef","day":1,"startPct":0.5,"targetPct":1.5})"));
}

TEST(GoalVault, FiveHundredTwelveByteCap) {
  std::string pad(600, 'a');
  const std::string longLine = R"({"v":1,"day":5,"by":"x","pad":")" + pad + R"("})";
  EXPECT_GT(longLine.size(), kMaxLine);
  EXPECT_FALSE(parseDayLine(longLine));
  // A device id over 32 bytes can't be written; every written line stays under the cap.
  std::string out = "untouched";
  EXPECT_FALSE(formatDayLine(day(1, std::string(33, 'x').c_str(), 1), out));
  EXPECT_EQ(out, "untouched");
  ASSERT_TRUE(
      formatDayLine(day(INT32_MAX, std::string(32, 'x').c_str(), INT32_MAX, true, UINT64_MAX, UINT64_MAX), out));
  EXPECT_LE(out.size(), kMaxLine);
  ChunkLine big = chunk(INT32_MAX, 0.99999, 1.0, INT32_MAX, UINT64_MAX);
  big.by = std::string(32, 'y');
  ASSERT_TRUE(formatChunkLine(big, out));
  EXPECT_LE(out.size(), kMaxLine);
}

TEST(GoalVault, BadLinesAreSkippedNotFatal) {
  const std::string text = std::string(R"({"v":1,"day":1,"by":"a","pages":3,"done":true})") + "\n" + "garbage\n\r\n" +
                           R"({"v":1,"day":2,"by":"a","pages":4,"done":true})" + "\r\n" +
                           R"({"v":1,"day":3,"by":"a","pa)";  // torn last line
  size_t bad = 0;
  const auto days = parseDays(text, &bad);
  ASSERT_EQ(days.size(), 2u);
  EXPECT_EQ(days[1].pages, 4);
  EXPECT_EQ(bad, 2u);
}

TEST(GoalVault, MergeDaysIsDeterministic) {
  const std::vector<DayLine> a = {day(2, "rdr-1", 5, false, 1), day(1, "phone", 9, true, 7)};
  const std::vector<DayLine> b = {day(2, "rdr-1", 3, true, 2), day(1, "rdr-1", 4, true, 1)};
  const auto ab = mergeDays(a, b);
  const auto ba = mergeDays(b, a);
  ASSERT_EQ(ab.size(), 3u);
  EXPECT_EQ(daysText(ab), daysText(ba));
  // Sorted by day then device.
  EXPECT_EQ(ab[0].by, "phone");
  EXPECT_EQ(ab[1].by, "rdr-1");
  EXPECT_EQ(ab[2].day, 2);
  // Pages take the max, done is sticky, n from the newer edit.
  EXPECT_EQ(ab[2].pages, 5);
  EXPECT_TRUE(ab[2].done);
  EXPECT_EQ(ab[2].n, 2u);
}

TEST(GoalVault, MergeChunksFollowsTheApp) {
  // Same plan length: the earlier start wins the plan; done is sticky.
  const auto m = mergeChunks({chunk(10, 0.30, 0.40, 5, 1)}, {chunk(10, 0.25, 0.35, 5, 2, true)});
  ASSERT_EQ(m.size(), 1u);
  EXPECT_DOUBLE_EQ(m[0].startPct, 0.25);
  EXPECT_DOUBLE_EQ(m[0].targetPct, 0.35);
  EXPECT_TRUE(m[0].done);
  EXPECT_EQ(m[0].n, 2u);
  // Replanned (remDays differ): the higher n wins the plan, start stays earliest.
  const auto r = mergeChunks({chunk(10, 0.30, 0.50, 5, 1)}, {chunk(10, 0.31, 0.45, 4, 9)});
  EXPECT_EQ(r[0].remDays, 4);
  EXPECT_DOUBLE_EQ(r[0].startPct, 0.30);
  EXPECT_DOUBLE_EQ(r[0].targetPct, 0.45);
  EXPECT_EQ(chunksText(mergeChunks({chunk(10, 0.30, 0.50, 5, 1)}, {chunk(10, 0.31, 0.45, 4, 9)})),
            chunksText(mergeChunks({chunk(10, 0.31, 0.45, 4, 9)}, {chunk(10, 0.30, 0.50, 5, 1)})));
}

TEST(GoalVault, MergeChunksKeepsTheNewest120) {
  std::vector<ChunkLine> many;
  for (int d = 0; d < 130; ++d) many.push_back(chunk(d, 0.1, 0.2, 3, 1));
  const auto m = mergeChunks(many, {});
  ASSERT_EQ(m.size(), kMaxChunks);
  EXPECT_EQ(m.front().day, 10);
  EXPECT_EQ(m.back().day, 129);
}

TEST(GoalVault, MigratedLogKeepsTheStreak) {
  // reading_log.json days: Dec 9, 10, 11 read; Dec 7 read; Dec 8 skipped; a zero day and a bad date.
  const auto own = daysFromLog(
      {{20261211, 30}, {20261209, 12}, {20261210, 1}, {20261207, 50}, {20261208, 0}, {20261340, 9}}, "rdr-0000abcd", 0);
  ASSERT_EQ(own.size(), 4u);
  const int64_t today = *epochDayFromYmd(20261211);
  EXPECT_EQ(streak(own, today), 3);
  EXPECT_EQ(streak(own, today + 1), 3);  // not read yet today: yesterday still counts
  EXPECT_EQ(streak(own, today + 2), 0);
  for (const auto& d : own) EXPECT_TRUE(d.done);
}

TEST(GoalVault, StreakSumsAcrossDevices) {
  const std::vector<DayLine> days = {day(100, "phone", 3), day(99, "rdr-1", 2), day(98, "phone", 1, false)};
  EXPECT_EQ(streak(days, 100), 2);
}

TEST(GoalVault, SaveOwnDaysKeepsOtherDevices) {
  MemFs fs;
  fs.files[kDaysPath] = std::string(R"({"v":1,"day":1,"by":"phone","pages":7,"done":true,"upd":0,"n":4})") + "\n";
  ASSERT_TRUE(saveOwnDays(fs, {day(1, "rdr-1", 2), day(2, "rdr-1", 3)}));
  const auto days = parseDays(fs.files[kDaysPath]);
  ASSERT_EQ(days.size(), 3u);
  EXPECT_EQ(days[0].by, "phone");
  EXPECT_EQ(days[0].pages, 7);
  // Unchanged data writes nothing.
  fs.cutAfter = 0;  // any write, rename or remove would throw
  EXPECT_NO_THROW(EXPECT_TRUE(saveOwnDays(fs, {day(1, "rdr-1", 2), day(2, "rdr-1", 3)})));
}

TEST(GoalVault, OversizedFileIsLeftAlone) {
  MemFs fs;
  fs.files[kDaysPath] = std::string(kMaxFile + 1, '\n');
  EXPECT_FALSE(saveOwnDays(fs, {day(1, "rdr-1", 2)}));
  EXPECT_EQ(fs.files[kDaysPath].size(), kMaxFile + 1);
}

// Cut power at every step of a save, with clean and torn writes: after
// recover() the file is always the old copy or the new one, never a mix.
TEST(GoalVault, PowerCutAtEveryStepKeepsOldOrNew) {
  const std::string oldText = daysText({day(1, "rdr-1", 2)});
  const std::string newText = daysText({day(1, "rdr-1", 2), day(2, "rdr-1", 5)});
  for (bool torn : {false, true}) {
    for (int cut = 0; cut < 12; ++cut) {
      MemFs fs;
      fs.files[kDaysPath] = oldText;
      fs.cutAfter = cut;
      fs.tornWrite = torn;
      bool finished = false;
      try {
        finished = saveAtomic(fs, kDaysPath, newText);
      } catch (const PowerCut&) {
      }
      fs.cutAfter = -1;
      recover(fs, kDaysPath);
      ASSERT_TRUE(fs.exists(kDaysPath)) << cut;
      const std::string& now = fs.files[kDaysPath];
      EXPECT_TRUE(now == oldText || now == newText) << "cut " << cut << " torn " << torn;
      if (finished) EXPECT_EQ(now, newText);
      EXPECT_FALSE(fs.exists(std::string(kDaysPath) + ".tmp"));
      EXPECT_FALSE(fs.exists(std::string(kDaysPath) + ".bak"));
    }
  }
}

TEST(GoalVault, FirstSaveSurvivesAPowerCut) {
  for (int cut = 0; cut < 8; ++cut) {
    MemFs fs;
    fs.cutAfter = cut;
    try {
      saveOwnDays(fs, {day(1, "rdr-1", 2)});
    } catch (const PowerCut&) {
    }
    fs.cutAfter = -1;
    recover(fs, kDaysPath);
    if (fs.exists(kDaysPath)) EXPECT_EQ(parseDays(fs.files[kDaysPath]).size(), 1u);
    EXPECT_FALSE(fs.exists(std::string(kDaysPath) + ".tmp"));
  }
}

TEST(GoalVaultChunk, TargetSplitsWhatIsLeft) {
  // 40% read, 100 goal pages left, 10 today: a tenth of the remaining 60%.
  EXPECT_NEAR(chunkTargetPct(0.4, 10, 100), 0.46, 1e-9);
  EXPECT_NEAR(chunkTargetPct(0.0, 25, 100), 0.25, 1e-9);
  EXPECT_DOUBLE_EQ(chunkTargetPct(0.9, 50, 50), 1.0);     // the rest of the book
  EXPECT_DOUBLE_EQ(chunkTargetPct(0.9, 60, 50), 1.0);     // more than is left
  EXPECT_DOUBLE_EQ(chunkTargetPct(0.5, 10, 0), 1.0);      // nothing known to be left
  EXPECT_NEAR(chunkTargetPct(-1.0, 10, 100), 0.1, 1e-9);  // start clamped to 0
  EXPECT_DOUBLE_EQ(chunkTargetPct(std::nan(""), 0, 100), 0.0);
}

TEST(GoalVaultChunk, MakeChunkUsesThousandCharPages) {
  const auto c = makeChunk(kId, 20798, 0.123456, 12, 240, 0, false, false);
  EXPECT_EQ(c.id, kId);
  EXPECT_EQ(c.day, 20798);
  EXPECT_DOUBLE_EQ(c.startPct, 0.1235);
  EXPECT_GE(c.targetPct, c.startPct);
  EXPECT_EQ(c.pages, 12);
  EXPECT_EQ(c.chars, 12000);
  EXPECT_EQ(c.remDays, 1);  // at least one day
  std::string out;
  EXPECT_TRUE(formatChunkLine(c, out));
  EXPECT_LE(out.size(), kMaxLine);
}

TEST(GoalVaultChunk, PromptOncePerChunk) {
  const uint32_t today = 20261211;
  EXPECT_TRUE(chunkPromptDue(10, 0, 0, today));
  EXPECT_FALSE(chunkPromptDue(10, 0, today, today));    // already shown: no repeat nag
  EXPECT_FALSE(chunkPromptDue(10, 3, 0, today));        // pages still to read
  EXPECT_FALSE(chunkPromptDue(0, 0, 0, today));         // no chunk today (goals off / done)
  EXPECT_FALSE(chunkPromptDue(10, 0, 0, 0));            // clock unset
  EXPECT_TRUE(chunkPromptDue(10, 0, 20261210, today));  // yesterday's prompt: a new chunk today
}

TEST(GoalVaultChunk, SaveChunksMergesAndKeepsFlags) {
  MemFs fs;
  auto start = makeChunk(kId, 100, 0.2, 10, 100, 5, false, false);
  start.by = "rdr-1";
  ASSERT_TRUE(saveChunks(fs, {start}));
  auto done = start;
  done.done = true;
  ASSERT_TRUE(saveChunks(fs, {done}));
  auto keep = start;  // a stale copy without done: done stays on
  keep.keep = true;
  ASSERT_TRUE(saveChunks(fs, {keep}));
  const auto lines = parseChunks(fs.files[kChunksPath]);
  ASSERT_EQ(lines.size(), 1u);
  EXPECT_TRUE(lines[0].done);
  EXPECT_TRUE(lines[0].keep);
  EXPECT_NEAR(lines[0].startPct, 0.2, 1e-6);
  // The phone's chunk for another day is kept beside it.
  auto phone = makeChunk(kId, 101, 0.28, 10, 92, 4, false, false);
  phone.by = "phone";
  fs.files[kChunksPath] += chunksText({phone});
  ASSERT_TRUE(saveChunks(fs, {done}));
  EXPECT_EQ(parseChunks(fs.files[kChunksPath]).size(), 2u);
  // Unchanged: nothing written.
  fs.cutAfter = 0;
  EXPECT_NO_THROW(EXPECT_TRUE(saveChunks(fs, {done})));
}

TEST(GoalVaultChunk, SaveChunksSurvivesPowerCuts) {
  auto a = makeChunk(kId, 100, 0.2, 10, 100, 5, false, false);
  auto b = a;
  b.done = true;
  const std::string oldText = chunksText({a});
  const std::string newText = chunksText({b});
  for (int cut = 0; cut < 12; ++cut) {
    MemFs fs;
    fs.files[kChunksPath] = oldText;
    fs.cutAfter = cut;
    fs.tornWrite = cut % 2 == 0;
    try {
      saveChunks(fs, {b});
    } catch (const PowerCut&) {
    }
    fs.cutAfter = -1;
    recover(fs, kChunksPath);
    const std::string& now = fs.files[kChunksPath];
    EXPECT_TRUE(now == oldText || now == newText) << cut;
  }
}

TEST(GoalVaultChunk, BadLinesInChunksFileAreDropped) {
  MemFs fs;
  fs.files[kChunksPath] = "not json\n{\"v\":1,\"id\":\"short\",\"day\":1,\"startPct\":0,\"targetPct\":0.1}\n";
  auto c = makeChunk(kId, 5, 0.1, 3, 30, 2, false, false);
  ASSERT_TRUE(saveChunks(fs, {c}));
  size_t bad = 9;
  EXPECT_EQ(parseChunks(fs.files[kChunksPath], &bad).size(), 1u);
  EXPECT_EQ(bad, 0u);
}

}  // namespace

TEST(GoalVault, WritesKnowWhichFolderToCreate) {
  EXPECT_EQ(GoalVault::parentDir(GoalVault::kMetaPath), "/.crosspoint/sync");
  EXPECT_EQ(GoalVault::parentDir(std::string(GoalVault::kMetaPath) + ".tmp"), "/.crosspoint/sync");
  EXPECT_EQ(GoalVault::parentDir(GoalVault::kDaysPath), GoalVault::kDir);
  EXPECT_EQ(GoalVault::parentDir(GoalVault::kChunksPath), GoalVault::kDir);
  EXPECT_EQ(GoalVault::parentDir("/.crosspoint"), "");
  EXPECT_EQ(GoalVault::parentDir("/root.json"), "");
  EXPECT_EQ(GoalVault::parentDir("no-slash"), "");
}
