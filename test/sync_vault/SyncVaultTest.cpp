#include <gtest/gtest.h>

#include <map>
#include <stdexcept>

#include "BleSyncProtocol.h"
#include "SyncPrompt.h"
#include "SyncSessionPolicy.h"
#include "SyncVault.h"

using namespace SyncVault;

namespace {

const std::string kIdA = "0123456789abcdef0123456789abcdef";
const std::string kIdB = "fedcba9876543210fedcba9876543210";

Spot spot(const std::string& id, double pct, uint64_t n, const std::string& by = "rdr-0000abcd") {
  Spot s;
  s.id = id;
  s.progress = "/body/DocFragment[4]/body/p[12]";
  s.pct = pct;
  s.upd = 0;
  s.by = by;
  s.n = n;
  return s;
}

struct PowerCut : std::runtime_error {
  PowerCut() : std::runtime_error("power cut") {}
};

// In-memory SD card. `cutAfter` simulates a power cut before the Nth mutating
// call; `tornWrite` leaves half the data behind when the cut lands on a write.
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
    return files.erase(p) != 0;
  }

 private:
  bool tick() { return cutAfter >= 0 && ops++ >= cutAfter; }
};

}  // namespace

TEST(SyncVaultSpot, RoundTripsALine) {
  std::string line;
  ASSERT_TRUE(formatSpotLine(spot(kIdA, 0.4231, 7), line));
  EXPECT_LE(line.size(), kMaxLine);
  EXPECT_NE(line.find("\"v\":1"), std::string::npos);
  auto back = parseSpotLine(line);
  ASSERT_TRUE(back.has_value());
  EXPECT_EQ(back->id, kIdA);
  EXPECT_DOUBLE_EQ(back->pct, 0.4231);
  EXPECT_EQ(back->n, 7u);
  EXPECT_EQ(back->progress, "/body/DocFragment[4]/body/p[12]");
}

TEST(SyncVaultSpot, RejectsBadLines) {
  EXPECT_FALSE(parseSpotLine(""));
  EXPECT_FALSE(parseSpotLine("not json"));
  EXPECT_FALSE(parseSpotLine(R"({"v":2,"id":")" + kIdA + R"(","pct":0.1,"by":"r","n":1})"));
  EXPECT_FALSE(parseSpotLine(R"({"v":1,"id":"ABC","pct":0.1,"by":"r","n":1})"));
  EXPECT_FALSE(parseSpotLine(R"({"v":1,"id":")" + kIdA + R"(","pct":1.5,"by":"r","n":1})"));
  EXPECT_FALSE(parseSpotLine(R"({"v":1,"id":")" + kIdA + R"(","pct":0.1,"n":1})"));
  // A line cut off by a power loss mid-append.
  EXPECT_FALSE(parseSpotLine(R"({"v":1,"id":")" + kIdA + R"(","pct":0.1,"by)"));
  EXPECT_TRUE(parseSpotLine(R"({"v":1,"id":")" + kIdA +
                            R"(","pct":0.1,"by":"r","n":1})"
                            "\r"));
}

TEST(SyncVaultSpot, RejectsOverlongLines) {
  std::string pad(600, 'x');
  EXPECT_FALSE(parseSpotLine(R"({"v":1,"id":")" + kIdA + R"(","progress":")" + pad + R"(","pct":0.1,"by":"r","n":1})"));
  Spot s = spot(kIdA, 0.1, 1);
  s.progress = std::string(300, 'x');
  std::string line = "unchanged";
  EXPECT_FALSE(formatSpotLine(s, line));
  EXPECT_EQ(line, "unchanged");
}

TEST(SyncVaultMerge, NeverMovesBackward) {
  Spot local = spot(kIdA, 0.50, 10);
  EXPECT_EQ(mergeSpot(&local, spot(kIdA, 0.49, 99, "phone-1")), Merge::KeepLocal);
  EXPECT_EQ(mergeSpot(&local, spot(kIdA, 0.50, 99, "phone-1")), Merge::KeepLocal);
  EXPECT_EQ(mergeSpot(&local, spot(kIdA, 0.51, 1, "phone-1")), Merge::TakeRemote);
  EXPECT_EQ(mergeSpot(nullptr, spot(kIdA, 0.0, 1, "phone-1")), Merge::TakeRemote);
}

TEST(SyncVaultMerge, CounterDoesNotBeatPercentage) {
  // A newer edit from another device that is behind still loses: clocks and
  // counters never move a spot backward.
  SpotTable t;
  t.setLocal(spot(kIdA, 0.8, 5));
  EXPECT_EQ(t.applyRemote(spot(kIdA, 0.3, 500, "phone-1")), Merge::KeepLocal);
  EXPECT_DOUBLE_EQ(t.find(kIdA)->pct, 0.8);
}

TEST(SyncVaultTable, LocalReadingCanGoBack) {
  SpotTable t;
  t.setLocal(spot(kIdA, 0.8, 5));
  t.setLocal(spot(kIdA, 0.2, 6));
  EXPECT_DOUBLE_EQ(t.find(kIdA)->pct, 0.2);
  EXPECT_EQ(t.size(), 1u);
}

TEST(SyncVaultTable, LoadSkipsBadLinesAndKeepsFurthestDuplicate) {
  std::string a1, a2, b;
  ASSERT_TRUE(formatSpotLine(spot(kIdA, 0.30, 1), a1));
  ASSERT_TRUE(formatSpotLine(spot(kIdA, 0.60, 2), a2));
  ASSERT_TRUE(formatSpotLine(spot(kIdB, 0.10, 3), b));
  const std::string text = a2 + "\n" + "garbage\n" + a1 + "\r\n\n" + b + "\n" + a1.substr(0, 20);
  SpotTable t;
  EXPECT_EQ(t.loadText(text), 2u);
  EXPECT_EQ(t.badLines(), 2u);
  EXPECT_DOUBLE_EQ(t.find(kIdA)->pct, 0.60);
  EXPECT_EQ(t.latestBy("rdr-0000abcd")->id, kIdB);
  SpotTable again;
  EXPECT_EQ(again.loadText(t.toText()), 2u);
  EXPECT_EQ(again.badLines(), 0u);
}

TEST(SyncVaultFiles, ReadNeverTruncatesSilently) {
  MemFs fs;
  fs.files["/big"] = std::string(60000, 'a');
  std::string out;
  EXPECT_FALSE(fs.read("/big", out, 50000));
}

TEST(SyncVaultLoc, XPointerGoesInLoc) {
  Spot s = spot(kIdA, 0.5, 2);
  s.progress = "/body/DocFragment[4]/body/p[2]";
  std::string line;
  ASSERT_TRUE(formatSpotLine(s, line));
  EXPECT_NE(line.find(R"J("loc":[{"k":"xpointer","x":"/body/DocFragment[4]/body/p[2]"}])J"), std::string::npos) << line;
  EXPECT_EQ(line.find("progress"), std::string::npos);
  EXPECT_EQ(line.find("spine"), std::string::npos);
  auto back = parseSpotLine(line);
  ASSERT_TRUE(back);
  EXPECT_EQ(back->progress, s.progress);
  EXPECT_EQ(back->spine, 3);  // DocFragment[4] -> spine 3
}

TEST(SyncVaultLoc, TrimsLongXPointer) {
  const std::string deep =
      "/body/DocFragment[12]/body/div[3]/section[2]/div[1]/p[17]/span[4]/em[1]/a[2]/span[1]/text()[3].1234567";
  ASSERT_GT(deep.size(), kMaxLocX);
  // The reader passes the chapter ordinal of the top paragraph: that is M.
  EXPECT_EQ(trimXPointer(deep, 42), "/body/DocFragment[12]/body/p[42]");
  // Without it, p[17] here is the index inside div[1], not the chapter's 17th <p>: chapter start.
  EXPECT_EQ(trimXPointer(deep), "/body/DocFragment[12]/body/p[1]");
  // A body-level p[M] is the best guess there is.
  EXPECT_EQ(trimXPointer("/body/DocFragment[3]/body/p[9]/span[2]/text()[1].40"), "/body/DocFragment[3]/body/p[9]");
  EXPECT_EQ(trimXPointer("/body/DocFragment[5]/body/div[2]"), "/body/DocFragment[5]/body/p[1]");
  EXPECT_EQ(trimXPointer("epub:3:12"), "");
  Spot s = spot(kIdA, 0.5, 2);
  s.progress = trimXPointer(deep, 42);
  std::string line;
  ASSERT_TRUE(formatSpotLine(s, line));
  auto back = parseSpotLine(line);
  ASSERT_TRUE(back);
  EXPECT_EQ(back->progress, "/body/DocFragment[12]/body/p[42]");
  EXPECT_EQ(back->spine, 11);
}

TEST(SyncVaultLoc, ShortFormParagraph) {
  EXPECT_EQ(shortFormParagraph("/body/DocFragment[12]/body/p[42]"), 42);
  EXPECT_EQ(shortFormParagraph("/body/DocFragment[12]/body/p[42]/text()[1].3"), 0);
  EXPECT_EQ(shortFormParagraph("/body/DocFragment[12]/body/div[1]/p[2]"), 0);
  EXPECT_EQ(shortFormParagraph("/body/DocFragment[12]/body"), 0);
  EXPECT_EQ(shortFormParagraph("/body/DocFragment[12]/body/p[0]"), 0);
}

TEST(SyncVaultLoc, PlainBooksWritePageOnly) {
  Spot s = spot(kIdA, 0.25, 3);
  s.page = 41;  // 0-based
  s.pageCount = 168;
  std::string line;
  ASSERT_TRUE(formatSpotLine(s, line));
  EXPECT_NE(line.find(R"J("loc":[{"k":"page","x":"42/168"}])J"), std::string::npos) << line;
  EXPECT_EQ(line.find("xpointer"), std::string::npos);
  auto back = parseSpotLine(line);
  ASSERT_TRUE(back);
  EXPECT_EQ(back->page, 41);
  EXPECT_EQ(back->pageCount, 168);
  EXPECT_TRUE(back->progress.empty());
}

TEST(SyncVaultLoc, UnknownKindsSurviveRewrites) {
  const std::string in =
      R"J({"v":1,"id":")J" + kIdA +
      R"J(","pct":0.3,"upd":5,"by":"phone-1","n":4,"loc":[{"k":"cfi","x":"epubcfi(/6/14!/4/2/1:0)"},)J"
      R"J({"k":"xpointer","x":"/body/DocFragment[7]/body/p[3]"},{"k":"zz-new","x":"abc"},)J"
      R"J({"k":"xpointer","x":"/body/DocFragment[9]/body/p[1]"}]})J";
  SpotTable table;
  table.loadText(in + "\n");
  ASSERT_NE(table.find(kIdA), nullptr);
  EXPECT_EQ(table.find(kIdA)->progress, "/body/DocFragment[7]/body/p[3]");  // first per kind wins
  // This reader moves on in the same book: its own xpointer replaces, the rest is kept.
  Spot mine = spot(kIdA, 0.4, 9, "rdr-0000abcd");
  mine.progress = "/body/DocFragment[8]/body/p[2]";
  table.setLocal(mine);
  const std::string text = table.toText();
  EXPECT_NE(text.find(R"J({"k":"cfi","x":"epubcfi(/6/14!/4/2/1:0)"})J"), std::string::npos) << text;
  EXPECT_NE(text.find(R"J({"k":"zz-new","x":"abc"})J"), std::string::npos) << text;
  EXPECT_NE(text.find("DocFragment[8]"), std::string::npos);
  EXPECT_EQ(text.find("DocFragment[7]"), std::string::npos);
  // And a further remote spot keeps them too.
  Spot remote = spot(kIdA, 0.6, 5, "phone-1");
  remote.progress = "/body/DocFragment[10]/body/p[1]";
  EXPECT_EQ(table.applyRemote(remote), Merge::TakeRemote);
  EXPECT_NE(table.toText().find("zz-new"), std::string::npos);
}

TEST(SyncVaultLoc, PctAloneDecides) {
  Spot local = spot(kIdA, 0.5, 2);
  local.progress = "/body/DocFragment[20]/body/p[1]";
  Spot remote = spot(kIdA, 0.4, 3, "phone-1");
  remote.progress = "/body/DocFragment[30]/body/p[1]";
  EXPECT_EQ(mergeSpot(&local, remote), Merge::KeepLocal);
}

TEST(BleProtocol, SpotMatchesPhoneFields) {
  Spot s = spot(kIdA, 0.425, 7, "rdr-0000abcd");
  s.progress = "/body/DocFragment[4]/body/p[2]";
  s.spine = 3;
  s.page = 1;
  std::string json;
  ASSERT_TRUE(BleSyncProtocol::spotToJson(s, json));
  for (const char* key : {"\"docId\"", "\"progress\"", "\"percentage\"", "\"spineIndex\"", "\"pageInSection\"",
                          "\"timestamp\"", "\"device\"", "\"deviceId\"", "\"counter\""}) {
    EXPECT_NE(json.find(key), std::string::npos) << key;
  }
  EXPECT_EQ(json.find("\"v\""), std::string::npos);
  auto back = BleSyncProtocol::spotFromJson(json);
  ASSERT_TRUE(back);
  EXPECT_EQ(back->progress, s.progress);
  EXPECT_DOUBLE_EQ(back->pct, 0.425);
  EXPECT_EQ(back->spine, 3);
  EXPECT_EQ(back->n, 7u);
  EXPECT_EQ(BleSyncProtocol::queryJson(kIdA), "{\"docId\":\"" + kIdA + "\"}");
}

TEST(BleProtocol, ParsesPhoneResults) {
  // The example result from the phone's protocol doc.
  const std::string ok = R"({"type":"spot","status":"ok","docId":"f00dbabe0123456789abcdef01234567",)"
                         R"("progress":"/body/DocFragment[4]/body/p[2]","percentage":0.425,"spineIndex":3,)"
                         R"("pageInSection":1,"timestamp":1796580000,"device":"Xteink X4 Pro","deviceId":"x4-01",)"
                         R"("counter":7,"phoneAhead":true})";
  auto r = BleSyncProtocol::parseResult(ok);
  ASSERT_EQ(r.status, BleSyncProtocol::Result::Status::Ok);
  EXPECT_TRUE(r.phoneAhead);
  EXPECT_EQ(r.spot.spine, 3);
  EXPECT_EQ(BleSyncProtocol::parseResult(R"({"status":"not_found"})").status,
            BleSyncProtocol::Result::Status::NotFound);
  EXPECT_EQ(BleSyncProtocol::parseResult(R"({"status":"ok","docId":"bad"})").status,
            BleSyncProtocol::Result::Status::Bad);
  EXPECT_EQ(BleSyncProtocol::parseResult("garbage").status, BleSyncProtocol::Result::Status::Bad);
}

TEST(BleProtocol, FramesAndReassembles) {
  auto single = BleSyncProtocol::frame("{\"a\":1}", 247);
  ASSERT_EQ(single.size(), 1u);
  EXPECT_EQ(static_cast<uint8_t>(single[0][0]), 0x01);
  BleSyncProtocol::Reassembler r;
  EXPECT_EQ(r.add(single[0]), BleSyncProtocol::Reassembler::State::Done);
  EXPECT_EQ(r.message(), "{\"a\":1}");

  const std::string big(1000, 'x');
  auto frames = BleSyncProtocol::frame(big, 247);
  ASSERT_GT(frames.size(), 1u);
  for (const auto& f : frames) {
    EXPECT_LE(f.size(), 244u);
    EXPECT_EQ(static_cast<uint8_t>(f[0]), 0x81);
  }
  BleSyncProtocol::Reassembler m;
  for (size_t i = 0; i + 1 < frames.size(); ++i) {
    EXPECT_EQ(m.add(frames[i]), BleSyncProtocol::Reassembler::State::NeedMore);
  }
  EXPECT_EQ(m.add(frames.back()), BleSyncProtocol::Reassembler::State::Done);
  EXPECT_EQ(m.message(), big);

  BleSyncProtocol::Reassembler gap;
  gap.add(frames[0]);
  EXPECT_EQ(gap.add(frames[2]), BleSyncProtocol::Reassembler::State::Bad);
  EXPECT_TRUE(BleSyncProtocol::frame(std::string(70000, 'x'), 247).empty());
}

// --- this reader's own spot (book close) ---------------------------------------

TEST(SyncVaultOwn, SavesOnlyWhenTheSpotMoves) {
  MemFs fs;
  int writes = 0;
  ASSERT_TRUE(saveOwnSpot(fs, spot(kIdA, 0.25, 0)));
  const auto first = fs.files[kSpotsPath];
  ASSERT_EQ(first.back(), '\n');
  auto line = parseSpotLine(first.substr(0, first.size() - 1));
  ASSERT_TRUE(line);
  EXPECT_EQ(line->n, 1u);
  fs.cutAfter = 0;  // any file write now would throw
  EXPECT_NO_THROW(writes += saveOwnSpot(fs, spot(kIdA, 0.25, 0)) ? 0 : 1);
  fs.cutAfter = -1;
  EXPECT_EQ(fs.files[kSpotsPath], first);
  EXPECT_EQ(writes, 0);  // returned true without touching the card
}

TEST(SyncVaultOwn, OwnReadingMayGoBackAndCounterClimbs) {
  MemFs fs;
  ASSERT_TRUE(saveOwnSpot(fs, spot(kIdB, 0.9, 0, "and-phone")));  // the phone's line, n = 1
  ASSERT_TRUE(saveOwnSpot(fs, spot(kIdA, 0.6, 0)));
  ASSERT_TRUE(saveOwnSpot(fs, spot(kIdA, 0.4, 0)));  // went back on the reader itself
  SpotTable t;
  t.loadText(fs.files[kSpotsPath]);
  ASSERT_EQ(t.size(), 2u);
  EXPECT_DOUBLE_EQ(t.find(kIdA)->pct, 0.4);
  EXPECT_EQ(t.find(kIdA)->n, 3u);
  EXPECT_EQ(t.find(kIdB)->by, "and-phone");  // other devices' lines survive
  EXPECT_EQ(t.latestBy("rdr-0000abcd")->id, kIdA);
}

TEST(SyncVaultOwn, KeepsPhoneLocKinds) {
  MemFs fs;
  fs.files[kSpotsPath] = std::string(R"J({"v":1,"id":")J") + kIdA +
                         R"J(","pct":0.1,"upd":0,"by":"and-phone","n":4,"loc":[{"k":"cfi","x":"epubcfi(/6/4)"}]})J" +
                         "\n";
  ASSERT_TRUE(saveOwnSpot(fs, spot(kIdA, 0.2, 0)));
  EXPECT_NE(fs.files[kSpotsPath].find("epubcfi(/6/4)"), std::string::npos);
  EXPECT_NE(fs.files[kSpotsPath].find(R"J("n":5)J"), std::string::npos);
}

TEST(SyncVaultOwn, OversizedFileIsNeverOverwritten) {
  MemFs fs;
  fs.files[kSpotsPath] = std::string(kMaxSpotsFile + 1, 'x');
  EXPECT_FALSE(saveOwnSpot(fs, spot(kIdA, 0.2, 0)));
  EXPECT_EQ(fs.files[kSpotsPath].size(), kMaxSpotsFile + 1);
}

// Cut the power before every file operation of a save, clean or torn, then boot:
// spots.jsonl holds the old table or the new one, whole, and the retry lands.
TEST(SyncVaultOwn, PowerCutAtEveryStepKeepsOldOrNew) {
  for (bool torn : {false, true}) {
    for (int cut = 0; cut < 12; ++cut) {
      MemFs fs;
      std::string old;
      ASSERT_TRUE(formatSpotLine(spot(kIdB, 0.7, 3, "and-phone"), old));
      fs.files[kSpotsPath] = old + "\n";
      fs.cutAfter = cut;
      fs.tornWrite = torn;
      bool finished = false;
      try {
        finished = saveOwnSpot(fs, spot(kIdA, 0.3, 0));
      } catch (const PowerCut&) {
      }
      fs.cutAfter = -1;
      GoalVault::recover(fs, kSpotsPath);
      ASSERT_TRUE(fs.exists(kSpotsPath)) << "cut " << cut;
      SpotTable t;
      t.loadText(fs.files[kSpotsPath]);
      EXPECT_EQ(t.badLines(), 0u) << "cut " << cut;
      ASSERT_TRUE(t.size() == 1 || t.size() == 2) << "cut " << cut;
      EXPECT_NE(t.find(kIdB), nullptr) << "cut " << cut;
      if (finished) {
        EXPECT_EQ(t.size(), 2u);
      }
      EXPECT_FALSE(fs.exists(std::string(kSpotsPath) + ".tmp"));
      ASSERT_TRUE(saveOwnSpot(fs, spot(kIdA, 0.3, 0)));
      SpotTable after;
      after.loadText(fs.files[kSpotsPath]);
      EXPECT_EQ(after.size(), 2u);
    }
  }
}

// --- wire protocol, more edges --------------------------------------------------

TEST(BleProtocol, MtuRange) {
  EXPECT_TRUE(BleSyncProtocol::frame("{}", 22).empty());
  const std::string msg(300, 'y');
  for (uint16_t mtu : {static_cast<uint16_t>(23), static_cast<uint16_t>(185), static_cast<uint16_t>(247)}) {
    auto frames = BleSyncProtocol::frame(msg, mtu);
    ASSERT_FALSE(frames.empty()) << mtu;
    BleSyncProtocol::Reassembler r;
    BleSyncProtocol::Reassembler::State st = BleSyncProtocol::Reassembler::State::Bad;
    for (const auto& f : frames) {
      EXPECT_LE(f.size(), static_cast<size_t>(mtu - 3)) << mtu;
      st = r.add(f);
    }
    EXPECT_EQ(st, BleSyncProtocol::Reassembler::State::Done) << mtu;
    EXPECT_EQ(r.message(), msg) << mtu;
  }
  // 23-byte MTU: 17-byte slices, 255 frames at most.
  EXPECT_TRUE(BleSyncProtocol::frame(std::string(17 * 255 + 1, 'z'), 23).empty());
}

TEST(BleProtocol, RejectsOutOfOrderMismatchedAndOversized) {
  auto frames = BleSyncProtocol::frame(std::string(1000, 'x'), 247);
  ASSERT_GE(frames.size(), 3u);
  BleSyncProtocol::Reassembler dup;
  dup.add(frames[0]);
  EXPECT_EQ(dup.add(frames[0].substr(0, 1) + std::string(1, '\x00') + frames[0].substr(2)),
            BleSyncProtocol::Reassembler::State::NeedMore);  // seq 0 again restarts the message
  BleSyncProtocol::Reassembler mid;
  EXPECT_EQ(mid.add(frames[1]), BleSyncProtocol::Reassembler::State::Bad);  // no start
  BleSyncProtocol::Reassembler wrongTotal;
  wrongTotal.add(frames[0]);
  std::string f1 = frames[1];
  f1[2] = static_cast<char>(f1[2] + 1);
  EXPECT_EQ(wrongTotal.add(f1), BleSyncProtocol::Reassembler::State::Bad);
  BleSyncProtocol::Reassembler junk;
  EXPECT_EQ(junk.add(""), BleSyncProtocol::Reassembler::State::Bad);
  EXPECT_EQ(junk.add(std::string("\x7f{}")), BleSyncProtocol::Reassembler::State::Bad);
  EXPECT_EQ(junk.add(std::string("\x81\x00\x00")), BleSyncProtocol::Reassembler::State::Bad);
  // A peer that sends oversized frames is cut off at 64 KB.
  BleSyncProtocol::Reassembler big;
  BleSyncProtocol::Reassembler::State st = BleSyncProtocol::Reassembler::State::NeedMore;
  for (int i = 0; i < 70 && st == BleSyncProtocol::Reassembler::State::NeedMore; ++i) {
    std::string f;
    f.push_back(static_cast<char>(0x81));
    f.push_back(static_cast<char>(i));
    f.push_back(static_cast<char>(70));
    f.append(1000, 'q');
    st = big.add(f);
  }
  EXPECT_EQ(st, BleSyncProtocol::Reassembler::State::Bad);
  // After a bad frame the next single frame still works.
  EXPECT_EQ(big.add(BleSyncProtocol::frame("{}", 247)[0]), BleSyncProtocol::Reassembler::State::Done);
}

TEST(BleProtocol, ResultAlwaysCarriesStatusPhoneAheadAndPercentage) {
  // Companion app: spot_result always has status, phoneAhead and percentage.
  const std::string behind =
      std::string(R"({"type":"spot_result","status":"ok","phoneAhead":false,"percentage":0.1,"docId":")") + kIdA +
      R"(","deviceId":"and-phone","progress":"/body/DocFragment[2]/body/p[1]"})";
  auto r = BleSyncProtocol::parseResult(behind);
  ASSERT_EQ(r.status, BleSyncProtocol::Result::Status::Ok);
  EXPECT_FALSE(r.phoneAhead);
  EXPECT_NEAR(r.spot.pct, 0.1, 1e-6);
  // Missing optional fields fall back to their defaults.
  EXPECT_EQ(r.spot.spine, 0);
  EXPECT_EQ(r.spot.upd, 0u);
  EXPECT_EQ(r.spot.page, 0);
  EXPECT_EQ(r.spot.n, 0u);
  const auto nf =
      BleSyncProtocol::parseResult(R"({"type":"spot_result","status":"not_found","phoneAhead":false,"percentage":0})");
  EXPECT_EQ(nf.status, BleSyncProtocol::Result::Status::NotFound);
  EXPECT_FALSE(nf.phoneAhead);
}

TEST(BleProtocol, SpotJsonDefaultsForPlainBooks) {
  Spot s = spot(kIdA, 0.5, 2);
  s.progress.clear();
  std::string json;
  ASSERT_TRUE(BleSyncProtocol::spotToJson(s, json));
  EXPECT_NE(json.find("/body/DocFragment[1]/body/p[1]"), std::string::npos);
  EXPECT_NE(json.find(R"("device":"Xteink X4 Pro")"), std::string::npos);
  Spot bad = s;
  bad.id = "nope";
  EXPECT_FALSE(BleSyncProtocol::spotToJson(bad, json));
}

// --- Bluetooth session policy (PR 43) -------------------------------------------

TEST(SyncSession, RunsOnlyWithSettingRadioAndBudget) {
  using SyncSessionPolicy::sessionAllowed;
  EXPECT_TRUE(sessionAllowed(true, true, true, false, 0));
  EXPECT_TRUE(sessionAllowed(true, true, true, false, 1));
  EXPECT_FALSE(sessionAllowed(false, true, true, false, 0));  // setting off: radio never starts
  EXPECT_FALSE(sessionAllowed(true, false, true, false, 0));  // memory handed back at boot
  EXPECT_FALSE(sessionAllowed(true, true, false, false, 0));  // Wi-Fi on
  EXPECT_FALSE(sessionAllowed(true, true, true, true, 0));    // one at a time
  EXPECT_FALSE(sessionAllowed(true, true, true, false, 2));   // two per boot
}

TEST(SyncSession, UsesOnlyOkAnswersForTheBookAsked) {
  BleSyncProtocol::Result ok;
  ok.status = BleSyncProtocol::Result::Status::Ok;
  ok.spot = spot(kIdA, 0.5, 1, "and-phone");
  EXPECT_TRUE(SyncSessionPolicy::acceptPulled(ok, kIdA));
  EXPECT_FALSE(SyncSessionPolicy::acceptPulled(ok, kIdB));
  EXPECT_FALSE(SyncSessionPolicy::acceptPulled(ok, ""));
  BleSyncProtocol::Result nf = ok;
  nf.status = BleSyncProtocol::Result::Status::NotFound;
  EXPECT_FALSE(SyncSessionPolicy::acceptPulled(nf, kIdA));
  BleSyncProtocol::Result bad = ok;
  bad.status = BleSyncProtocol::Result::Status::Bad;
  EXPECT_FALSE(SyncSessionPolicy::acceptPulled(bad, kIdA));
}

TEST(SyncSession, PairWindowClosesEvenAcrossMillisWrap) {
  using SyncSessionPolicy::windowOver;
  EXPECT_FALSE(windowOver(1000, 1000, 60000));
  EXPECT_FALSE(windowOver(1000, 60999, 60000));
  EXPECT_TRUE(windowOver(1000, 61000, 60000));
  EXPECT_FALSE(windowOver(0xFFFFFF00u, 0x00000100u, 60000));  // 512 ms after a wrap
  EXPECT_TRUE(windowOver(0xFFFFFF00u, 60000u, 60000));
}

TEST(SyncSession, CodeKeepsLeadingZeros) {
  char out[8];
  SyncSessionPolicy::formatCode(42, out);
  EXPECT_STREQ(out, "000042");
  SyncSessionPolicy::formatCode(123456, out);
  EXPECT_STREQ(out, "123456");
  SyncSessionPolicy::formatCode(9123456, out);
  EXPECT_STREQ(out, "123456");
}

TEST(SyncSession, PulledSpotSavedOnlyWhenFurther) {
  MemFs fs;
  ASSERT_TRUE(saveOwnSpot(fs, spot(kIdA, 0.5, 0)));
  const std::string before = fs.files[kSpotsPath];
  EXPECT_EQ(applyRemoteSpot(fs, spot(kIdA, 0.4, 9, "and-phone")), Merge::KeepLocal);
  EXPECT_EQ(fs.files[kSpotsPath], before);  // never backward, no write
  EXPECT_EQ(applyRemoteSpot(fs, spot(kIdA, 0.7, 9, "and-phone")), Merge::TakeRemote);
  SpotTable t;
  ASSERT_TRUE(loadSpots(fs, t));
  EXPECT_DOUBLE_EQ(t.find(kIdA)->pct, 0.7);
  EXPECT_EQ(t.find(kIdA)->by, "and-phone");
  Spot bad = spot(kIdB, 1.5, 1, "and-phone");
  EXPECT_EQ(applyRemoteSpot(fs, bad), Merge::KeepLocal);
}

TEST(SyncSession, UnreadableVaultIsLeftAlone) {
  MemFs fs;
  fs.files[kSpotsPath] = std::string(kMaxSpotsFile + 1, 'x');
  SpotTable t;
  EXPECT_FALSE(loadSpots(fs, t));
  EXPECT_EQ(applyRemoteSpot(fs, spot(kIdA, 0.9, 1, "and-phone")), Merge::KeepLocal);
  EXPECT_EQ(fs.files[kSpotsPath].size(), kMaxSpotsFile + 1);
  MemFs empty;
  EXPECT_TRUE(loadSpots(empty, t));
  EXPECT_EQ(t.size(), 0u);
}

// --- Phone-ahead prompt and synced status (PR 44) -------------------------------

TEST(SyncPrompt, AsksOnlyWhenThePhoneIsAWholePercentAhead) {
  SpotTable t;
  t.applyRemote(spot(kIdA, 0.42, 5, "and-phone"));
  t.applyRemote(spot(kIdB, 0.80, 5, "rdr-0000abcd"));
  Spot out;
  EXPECT_TRUE(SyncPrompt::phoneAhead(t, kIdA, "rdr-0000abcd", 0.30, out));
  EXPECT_DOUBLE_EQ(out.pct, 0.42);
  EXPECT_FALSE(SyncPrompt::phoneAhead(t, kIdA, "rdr-0000abcd", 0.415, out));  // under a percent
  EXPECT_FALSE(SyncPrompt::phoneAhead(t, kIdA, "rdr-0000abcd", 0.50, out));   // reader is ahead
  EXPECT_FALSE(SyncPrompt::phoneAhead(t, kIdB, "rdr-0000abcd", 0.10, out));   // own spot
  EXPECT_FALSE(
      SyncPrompt::phoneAhead(t, "00112233445566778899aabbccddeeff", "rdr-0000abcd", 0.0, out));  // unknown book
  EXPECT_FALSE(SyncPrompt::phoneAhead(t, "", "rdr-0000abcd", 0.0, out));
}

TEST(SyncPrompt, PercentRoundsAndNeverClaimsTheEndEarly) {
  EXPECT_EQ(SyncPrompt::percentOf(0.0), 0);
  EXPECT_EQ(SyncPrompt::percentOf(-1.0), 0);
  EXPECT_EQ(SyncPrompt::percentOf(0.424), 42);
  EXPECT_EQ(SyncPrompt::percentOf(0.425), 43);
  EXPECT_EQ(SyncPrompt::percentOf(0.996), 99);
  EXPECT_EQ(SyncPrompt::percentOf(1.0), 100);
  EXPECT_EQ(SyncPrompt::jumpQuestion(0.42), "Phone is at 42% \xE2\x80\x94 jump?");
  EXPECT_EQ(SyncPrompt::jumpQuestion(0.07), "Phone is at 7% \xE2\x80\x94 jump?");
}

TEST(SyncPrompt, PlainPageUsesThePhonePageWhenCountsMatch) {
  Spot s = spot(kIdA, 0.5, 1, "and-phone");
  s.page = 37;
  s.pageCount = 200;
  EXPECT_EQ(SyncPrompt::plainPage(s, 200), 37);
  EXPECT_EQ(SyncPrompt::plainPage(s, 101), 50);  // different layout: by percent
  s.pct = 1.0;
  EXPECT_EQ(SyncPrompt::plainPage(s, 101), 100);
  EXPECT_EQ(SyncPrompt::plainPage(s, 0), 0);
}

TEST(SyncPrompt, SyncedAgoReadsLikeAPerson) {
  EXPECT_EQ(SyncPrompt::syncedAgo(false, 0, 999999), "");
  EXPECT_EQ(SyncPrompt::syncedAgo(true, 1000, 1000), "Synced just now");
  EXPECT_EQ(SyncPrompt::syncedAgo(true, 1000, 59999), "Synced just now");
  EXPECT_EQ(SyncPrompt::syncedAgo(true, 1000, 1000 + 5 * 60000), "Synced 5m ago");
  EXPECT_EQ(SyncPrompt::syncedAgo(true, 1000, 1000 + 59 * 60000 + 59000), "Synced 59m ago");
  EXPECT_EQ(SyncPrompt::syncedAgo(true, 1000, 1000 + 2 * 3600000), "Synced 2h ago");
  EXPECT_EQ(SyncPrompt::syncedAgo(true, 0, 3u * 86400000u), "Synced 3d ago");
  EXPECT_EQ(SyncPrompt::syncedAgo(true, 0xFFFFF000u, 0x00010000u), "Synced 1m ago");  // across a millis wrap
}

TEST(SyncPrompt, HudNoteIsQuietUnlessSyncedWithSyncOn) {
  const std::string ago = SyncPrompt::syncedAgo(true, 0, 5 * 60000);
  EXPECT_EQ(SyncPrompt::hudNote(true, ago), "Synced 5m ago");
  EXPECT_EQ(SyncPrompt::hudNote(false, ago), "");                                    // sync off: nothing
  EXPECT_EQ(SyncPrompt::hudNote(true, SyncPrompt::syncedAgo(false, 0, 99999)), "");  // before the first sync
}
