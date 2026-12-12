#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "MarkVault.h"

namespace {

using MarkVault::Kind;
using MarkVault::MarkLine;
using MarkVault::Mode;

struct PowerCut {};

class MemFs : public GoalVault::Fs {
 public:
  std::map<std::string, std::string> files;
  int cutAfter = -1;
  bool tornWrite = false;
  int ops = 0;
  int writes = 0;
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
    ++writes;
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

const std::string kDoc = "0123456789abcdef0123456789abcdef";
const std::string kMe = "rdr-0000abcd";
const std::string kPhone = "and-1234";

bool validUtf8(const std::string& s) {
  size_t i = 0;
  while (i < s.size()) {
    const auto c = static_cast<unsigned char>(s[i]);
    const size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (len == 0 || i + len > s.size()) return false;
    for (size_t k = 1; k < len; ++k) {
      if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
    }
    i += len;
  }
  return true;
}

MarkLine mark(const std::string& id, uint64_t n, const std::string& by, const std::string& quote = "q") {
  MarkLine m;
  m.id = id;
  m.book = kDoc;
  m.pct = 0.5;
  m.ch = 2;
  m.y = 0.25;
  m.quote = quote;
  m.by = by;
  m.n = n;
  m.upd = 1000;
  return m;
}

bool sameLines(const std::vector<MarkLine>& a, const std::vector<MarkLine>& b) {
  return MarkVault::text(a) == MarkVault::text(b);
}

// --- the app's helpers ---------------------------------------------------------

TEST(MarkVaultIds, Md5KnownVectors) {
  EXPECT_EQ(MarkVault::md5Hex(""), "d41d8cd98f00b204e9800998ecf8427e");
  EXPECT_EQ(MarkVault::md5Hex("abc"), "900150983cd24fb0d6963f7d28e17f72");
  EXPECT_EQ(MarkVault::md5Hex(std::string(100, 'a')), "36a92cc94a9e0fa21f625f8bfb007adf");
}

TEST(MarkVaultIds, IdsMatchTheAppFormula) {
  // md5("<kind>|<normalized book>|<payload>").take(16), computed independently.
  EXPECT_EQ(MarkVault::highlightId("  0123456789ABCDEF0123456789abcdef ", "  Hello world\n"), "17ac7c0bdf3df178");
  EXPECT_EQ(MarkVault::bookmarkId(kDoc, 3, 0.25), "7f6f6937dd5ff44d");
  EXPECT_EQ(MarkVault::bookmarkId(kDoc, 0, 0.0001), "6ce6646470991d9c");
  EXPECT_EQ(MarkVault::noteId(kDoc, " my note ", "the quote"), "eca5a250217a3e0b");
  EXPECT_EQ(MarkVault::highlightId(kDoc,
                                   "\xC2\xA0"
                                   "Caf\xC3\xA9 \xE2\x80\x94 na\xC3\xAFve\xE3\x80\x80"),
            "99564a868d9eaa03");
}

TEST(MarkVaultIds, KotlinDoubleText) {
  EXPECT_EQ(MarkVault::kotlinPct4(0.0), "0.0");
  EXPECT_EQ(MarkVault::kotlinPct4(1.0), "1.0");
  EXPECT_EQ(MarkVault::kotlinPct4(0.25), "0.25");
  EXPECT_EQ(MarkVault::kotlinPct4(0.0001), "1.0E-4");
  EXPECT_EQ(MarkVault::kotlinPct4(0.0009), "9.0E-4");
  EXPECT_EQ(MarkVault::kotlinPct4(0.001), "0.001");
  EXPECT_EQ(MarkVault::kotlinPct4(0.12345), "0.1235");
  EXPECT_EQ(MarkVault::normalizeDocId(" 0123456789ABCDEF0123456789ABCDEF "), kDoc);
  EXPECT_EQ(MarkVault::normalizeDocId("Not-A-Doc"), "not-a-doc");
}

// --- lines -----------------------------------------------------------------------

TEST(MarkVaultLines, ExactKeysAndOrder) {
  MarkLine m = mark("abcdef0123456789", 7, kMe, "Hi");
  m.label = "Ch 2";
  m.note = "n";
  EXPECT_EQ(MarkVault::formatLine(m),
            "{\"v\":1,\"id\":\"abcdef0123456789\",\"book\":\"" + kDoc +
                "\",\"pct\":0.5,\"ch\":2,\"y\":0.25,\"label\":\"Ch 2\",\"quote\":\"Hi\",\"note\":\"n\","
                "\"deleted\":false,\"upd\":1000,\"by\":\"rdr-0000abcd\",\"n\":7}");
}

TEST(MarkVaultLines, RoundTripsHighlightNoteAndBookmark) {
  const MarkLine h = MarkVault::fromHighlight(kDoc, "A line \xE2\x80\x94 quoted", 0.4321, 5, 3, 12);
  MarkLine n = mark(MarkVault::noteId(kDoc, "think", "q"), 2, kPhone);
  n.note = "think \"twice\"\nok";
  const MarkLine b = MarkVault::fromBookmark(kDoc, "Start", "It was a dark", 0.1, 1, 0, 0);
  for (const MarkLine& m : {h, n, b}) {
    const auto back = MarkVault::parseLine(MarkVault::formatLine(m));
    ASSERT_TRUE(back.has_value());
    EXPECT_EQ(MarkVault::formatLine(*back), MarkVault::formatLine(m));
    EXPECT_EQ(back->quote, m.quote);
    EXPECT_EQ(back->note, m.note);
    EXPECT_NEAR(back->pct, MarkVault::roundPct4(m.pct), 1e-6);
  }
  EXPECT_NEAR(h.y, 0.25, 1e-9);
  EXPECT_EQ(h.ch, 5);
  EXPECT_EQ(b.id, MarkVault::bookmarkId(kDoc, 1, 0.0));
  EXPECT_EQ(b.label, "Start");
}

TEST(MarkVaultLines, LongTextIsCutOnCharacterBoundariesWithin512Bytes) {
  std::string quote;
  for (int i = 0; i < 400; ++i) quote += "\xE2\x80\x94\xF0\x9F\x93\x96";  // em dash, book emoji
  MarkLine m = mark("abcdef0123456789", 1, kMe, quote);
  m.note = quote;
  m.label = quote;
  const std::string line = MarkVault::formatLine(m);
  ASSERT_FALSE(line.empty());
  EXPECT_LE(line.size(), 512u);
  EXPECT_TRUE(validUtf8(line));
  const auto back = MarkVault::parseLine(line);
  ASSERT_TRUE(back.has_value());
  EXPECT_FALSE(back->quote.empty());
  EXPECT_EQ(quote.compare(0, back->quote.size(), back->quote), 0);
  EXPECT_TRUE(validUtf8(back->quote));
  EXPECT_LE(back->quote.size(), 90u);
}

TEST(MarkVaultLines, TrimUtf8NeverSplitsACharacter) {
  const std::string s =
      "ab\xE2\x80\x94"
      "cd";
  EXPECT_EQ(MarkVault::trimUtf8(s, 3), "ab");
  EXPECT_EQ(MarkVault::trimUtf8(s, 5), "ab\xE2\x80\x94");
  EXPECT_EQ(MarkVault::trimUtf8(s, 100), s);
}

TEST(MarkVaultLines, TombstoneDropsText) {
  MarkLine m = mark("abcdef0123456789", 3, kMe, "secret quote");
  m.deleted = true;
  const auto back = MarkVault::parseLine(MarkVault::formatLine(m));
  ASSERT_TRUE(back.has_value());
  EXPECT_TRUE(back->deleted);
  EXPECT_TRUE(back->quote.empty());
}

TEST(MarkVaultLines, TornAndMalformedLinesAreSkipped) {
  const std::string good = MarkVault::formatLine(mark("aaaaaaaaaaaaaaaa", 1, kPhone));
  const std::string text = good + "\n" + good.substr(0, good.size() / 2) + "\n{\"v\":1,\"book\":\"x\"}\n" +
                           "{\"id\":\"b\",\"book\":\"x\",\"ch\":\"3\"}\nnot json\n{\"id\":\"" + std::string(600, 'z') +
                           "\",\"book\":\"x\"}\n" + MarkVault::formatLine(mark("bbbbbbbbbbbbbbbb", 2, kPhone));
  size_t bad = 0;
  const auto marks = MarkVault::parse(text, &bad);
  ASSERT_EQ(marks.size(), 2u);
  EXPECT_EQ(marks[0].id, "aaaaaaaaaaaaaaaa");
  EXPECT_EQ(marks[1].id, "bbbbbbbbbbbbbbbb");
  EXPECT_EQ(bad, 5u);
  // Unknown keys and a missing "v" are fine, like the app.
  EXPECT_TRUE(MarkVault::parseLine("{\"id\":\"c\",\"book\":\"x\",\"color\":\"red\"}").has_value());
}

// --- merge -----------------------------------------------------------------------

TEST(MarkVaultMerge, HigherNWinsInBothOrders) {
  const MarkLine older = mark("aaaaaaaaaaaaaaaa", 1, kMe, "old");
  const MarkLine newer = mark("aaaaaaaaaaaaaaaa", 2, kPhone, "new");
  EXPECT_EQ(MarkVault::mergeLine(older, newer).quote, "new");
  EXPECT_EQ(MarkVault::mergeLine(newer, older).quote, "new");
}

TEST(MarkVaultMerge, TombstonesWinTiesAndLoseToNewerEdits) {
  MarkLine dead = mark("aaaaaaaaaaaaaaaa", 4, kPhone);
  dead.deleted = true;
  const MarkLine live = mark("aaaaaaaaaaaaaaaa", 4, kMe, "q");
  EXPECT_TRUE(MarkVault::mergeLine(dead, live).deleted);
  EXPECT_TRUE(MarkVault::mergeLine(live, dead).deleted);
  const MarkLine revived = mark("aaaaaaaaaaaaaaaa", 5, kMe, "q");
  EXPECT_FALSE(MarkVault::mergeLine(dead, revived).deleted);
  EXPECT_FALSE(MarkVault::mergeLine(revived, dead).deleted);
}

TEST(MarkVaultMerge, TieBreakersAndBlankFill) {
  const MarkLine a = mark("aaaaaaaaaaaaaaaa", 3, kMe, "short");
  const MarkLine b = mark("aaaaaaaaaaaaaaaa", 3, kPhone, "much longer");
  EXPECT_EQ(MarkVault::mergeLine(a, b).quote, "much longer");
  EXPECT_EQ(MarkVault::mergeLine(b, a).quote, "much longer");
  const MarkLine c = mark("aaaaaaaaaaaaaaaa", 3, "zzz", "same");
  const MarkLine d = mark("aaaaaaaaaaaaaaaa", 3, "aaa", "same");
  EXPECT_EQ(MarkVault::mergeLine(c, d).by, "zzz");
  EXPECT_EQ(MarkVault::mergeLine(d, c).by, "zzz");
  MarkLine win = mark("aaaaaaaaaaaaaaaa", 9, kPhone, "");
  win.note = "added on phone";
  const MarkLine lose = mark("aaaaaaaaaaaaaaaa", 1, kMe, "kept quote");
  const MarkLine merged = MarkVault::mergeLine(lose, win);
  EXPECT_EQ(merged.quote, "kept quote");
  EXPECT_EQ(merged.note, "added on phone");
}

TEST(MarkVaultMerge, CommutativeAssociativeIdempotent) {
  MarkLine dead = mark("cccccccccccccccc", 7, kPhone);
  dead.deleted = true;
  const std::vector<MarkLine> a = {mark("aaaaaaaaaaaaaaaa", 1, kMe, "a1"), mark("cccccccccccccccc", 2, kMe)};
  const std::vector<MarkLine> b = {mark("aaaaaaaaaaaaaaaa", 3, kPhone, "a3"), dead};
  const std::vector<MarkLine> c = {mark("bbbbbbbbbbbbbbbb", 1, kPhone), mark("aaaaaaaaaaaaaaaa", 2, kMe, "a2")};
  EXPECT_TRUE(sameLines(MarkVault::merge(a, b), MarkVault::merge(b, a)));
  EXPECT_TRUE(sameLines(MarkVault::merge(MarkVault::merge(a, b), c), MarkVault::merge(a, MarkVault::merge(b, c))));
  const auto ab = MarkVault::merge(a, b);
  EXPECT_TRUE(sameLines(MarkVault::merge(ab, ab), ab));
  ASSERT_EQ(ab.size(), 2u);
  EXPECT_EQ(ab[0].quote, "a3");
  EXPECT_TRUE(ab[1].deleted);
}

// --- the reader's own marks -------------------------------------------------------

TEST(MarkVaultOwn, SaveAddsEditsAndTombstonesOnlyItsOwnMarks) {
  std::vector<MarkLine> vault = {mark("pppppppppppppppp", 20, kPhone, "phone one")};
  const MarkLine h1 = MarkVault::fromHighlight(kDoc, "first", 0.1, 1, 1, 4);
  const MarkLine h2 = MarkVault::fromHighlight(kDoc, "second", 0.2, 1, 2, 4);
  ASSERT_TRUE(MarkVault::applyOwn(vault, kDoc, {h1, h2}, kMe, 50, Mode::Save));
  ASSERT_EQ(vault.size(), 3u);
  uint64_t maxN = 0;
  for (const auto& v : vault) maxN = std::max(maxN, v.n);
  EXPECT_EQ(maxN, 22u);
  EXPECT_FALSE(MarkVault::applyOwn(vault, kDoc, {h1, h2}, kMe, 60, Mode::Save));  // no change, no write
  ASSERT_TRUE(MarkVault::applyOwn(vault, kDoc, {h2}, kMe, 70, Mode::Save));       // first removed
  int dead = 0;
  for (const auto& v : vault) {
    if (v.id == h1.id) {
      EXPECT_TRUE(v.deleted);
      EXPECT_EQ(v.n, 23u);
      ++dead;
    }
    if (v.by == kPhone) EXPECT_FALSE(v.deleted);  // never touched
  }
  EXPECT_EQ(dead, 1);
  ASSERT_TRUE(MarkVault::applyOwn(vault, kDoc, {h1, h2}, kMe, 80, Mode::Save));  // highlighted again
  for (const auto& v : vault) {
    if (v.id == h1.id) EXPECT_FALSE(v.deleted);
  }
}

TEST(MarkVaultOwn, PhoneEditsAndDeletesAreNotOverwritten) {
  const MarkLine h = MarkVault::fromHighlight(kDoc, "shared", 0.3, 2, 0, 1);
  MarkLine phoneDead = h;
  phoneDead.by = kPhone;
  phoneDead.n = 9;
  phoneDead.deleted = true;
  std::vector<MarkLine> vault = {phoneDead};
  EXPECT_FALSE(MarkVault::applyOwn(vault, kDoc, {h}, kMe, 1, Mode::Save));
  EXPECT_TRUE(vault[0].deleted);
}

TEST(MarkVaultOwn, MigrationOnlyAddsWhatTheVaultHasNeverSeen) {
  const MarkLine b1 = MarkVault::fromBookmark(kDoc, "", "Call me", 0.01, 0, 0, 10);
  const MarkLine b2 = MarkVault::fromBookmark(kDoc, "Fight", "The ship", 0.6, 30, 5, 10);
  MarkLine gone = b2;
  gone.by = kMe;
  gone.deleted = true;
  gone.n = 4;
  std::vector<MarkLine> vault = {gone};
  ASSERT_TRUE(MarkVault::applyOwn(vault, kDoc, {b1, b2}, kMe, 0, Mode::Migrate));
  ASSERT_EQ(vault.size(), 2u);
  for (const auto& v : vault) {
    if (v.id == b2.id) EXPECT_TRUE(v.deleted);  // a delete is not undone by an old file
    if (v.id == b1.id) EXPECT_EQ(v.n, 5u);
  }
  EXPECT_FALSE(MarkVault::applyOwn(vault, kDoc, {b1, b2}, kMe, 0, Mode::Migrate));
}

TEST(MarkVaultOwn, LegacyPerBookEntriesMigrateIntoTheVaultFile) {
  MemFs fs;
  fs.files[MarkVault::kHighlightsPath] = MarkVault::formatLine(mark("pppppppppppppppp", 3, kPhone)) + "\n";
  // Entries as HighlightFile / BookmarkFile load them from the per-book JSON.
  const std::vector<MarkLine> legacyHl = {MarkVault::fromHighlight(kDoc, "one", 0.1, 1, 0, 3),
                                          MarkVault::fromHighlight(kDoc, "two", 0.2, 2, 1, 3)};
  const std::vector<MarkLine> legacyBm = {MarkVault::fromBookmark(kDoc, "", "page", 0.3, 3, 0, 3)};
  ASSERT_TRUE(MarkVault::saveOwn(fs, Kind::Highlight, kDoc, legacyHl, kMe, 0, Mode::Migrate));
  ASSERT_TRUE(MarkVault::saveOwn(fs, Kind::Bookmark, kDoc, legacyBm, kMe, 0, Mode::Migrate));
  EXPECT_EQ(MarkVault::parse(fs.files[MarkVault::kHighlightsPath]).size(), 3u);
  EXPECT_EQ(MarkVault::parse(fs.files[MarkVault::kBookmarksPath]).size(), 1u);
  EXPECT_EQ(fs.files.count(MarkVault::kNotesPath), 0u);
  const int writes = fs.writes;
  ASSERT_TRUE(MarkVault::saveOwn(fs, Kind::Highlight, kDoc, legacyHl, kMe, 0, Mode::Migrate));
  EXPECT_EQ(fs.writes, writes);  // second open: nothing new, nothing written
}

TEST(MarkVaultOwn, OversizedOrUnreadableFileIsNeverOverwritten) {
  MemFs fs;
  fs.files[MarkVault::kNotesPath] = std::string(GoalVault::kMaxFile + 1, 'x');
  EXPECT_FALSE(MarkVault::saveOwn(fs, Kind::Note, kDoc, {mark("aaaaaaaaaaaaaaaa", 0, kMe)}, kMe, 0, Mode::Save));
  EXPECT_EQ(fs.files[MarkVault::kNotesPath].size(), GoalVault::kMaxFile + 1);
}

TEST(MarkVaultOwn, PowerCutAtEveryStepKeepsOldOrNewFile) {
  for (const bool torn : {false, true}) {
    for (int cut = 0; cut < 12; ++cut) {
      MemFs fs;
      fs.files[MarkVault::kHighlightsPath] = MarkVault::formatLine(mark("pppppppppppppppp", 3, kPhone)) + "\n";
      const MarkLine h = MarkVault::fromHighlight(kDoc, "new one", 0.5, 4, 1, 2);
      fs.cutAfter = cut;
      fs.tornWrite = torn;
      bool finished = false;
      try {
        finished = MarkVault::saveOwn(fs, Kind::Highlight, kDoc, {h}, kMe, 9, Mode::Save);
      } catch (const PowerCut&) {
      }
      // Next boot.
      fs.cutAfter = -1;
      GoalVault::recover(fs, MarkVault::kHighlightsPath);
      ASSERT_TRUE(fs.exists(MarkVault::kHighlightsPath)) << "cut " << cut;
      size_t bad = 0;
      const auto marks = MarkVault::parse(fs.files[MarkVault::kHighlightsPath], &bad);
      EXPECT_EQ(bad, 0u) << "cut " << cut;
      ASSERT_TRUE(marks.size() == 1 || marks.size() == 2) << "cut " << cut;
      bool phoneKept = false;
      for (const auto& m : marks) phoneKept |= m.by == kPhone;
      EXPECT_TRUE(phoneKept) << "cut " << cut;
      if (finished) EXPECT_EQ(marks.size(), 2u);
      // And the retry lands.
      ASSERT_TRUE(MarkVault::saveOwn(fs, Kind::Highlight, kDoc, {h}, kMe, 9, Mode::Save));
      EXPECT_EQ(MarkVault::parse(fs.files[MarkVault::kHighlightsPath]).size(), 2u);
    }
  }
}

}  // namespace
