#include <gtest/gtest.h>

#include <vector>

#include "activities/reader/ProgressFile.h"

namespace {

const std::string kCache = "/.crosspoint/epub_123";
const std::string kFinal = kCache + "/progress.bin";
const std::string kTmp = kCache + "/progress.bin.tmp";
const std::string kSlotA = kCache + "/progress.a";
const std::string kSlotB = kCache + "/progress.b";

std::vector<uint8_t> record(uint8_t spine, uint8_t page) { return {spine, 0, page, 0, 30, 0, 7, 0, 0, 0}; }

uint32_t seqOf(const std::string& slot) {
  const auto& b = *fake::files[slot];
  return b[4] | (b[5] << 8) | (b[6] << 16) | (static_cast<uint32_t>(b[7]) << 24);
}

class ProgressFileTest : public ::testing::Test {
 protected:
  void SetUp() override {
    fake::reset();
    ProgressFile::forgetCache();
  }
  int read(std::vector<uint8_t>& out, bool promote = true) {
    out.assign(10, 0xEE);
    const int n = ProgressFile::read("T", kCache, out.data(), out.size(), promote);
    if (n >= 0) out.resize(n);
    return n;
  }
  bool write(const std::vector<uint8_t>& r) { return ProgressFile::writeAtomic(kCache, r.data(), r.size()); }
  // What a reboot looks like: RAM forgets the newest slot, the card keeps it.
  void reboot() { ProgressFile::forgetCache(); }
};

TEST_F(ProgressFileTest, RoundTrip) {
  ASSERT_TRUE(write(record(3, 12)));
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(3, 12));
  EXPECT_FALSE(fake::has(kTmp));
  EXPECT_FALSE(fake::has(kFinal));
}

TEST_F(ProgressFileTest, NothingSavedReadsAsNone) {
  std::vector<uint8_t> got;
  EXPECT_EQ(read(got), -1);
}

TEST_F(ProgressFileTest, SavesAlternateSlotsWithRisingSequence) {
  ASSERT_TRUE(write(record(1, 1)));
  ASSERT_TRUE(write(record(1, 2)));
  ASSERT_TRUE(write(record(1, 3)));
  ASSERT_EQ(fake::files[kSlotA]->size(), 32u);
  ASSERT_EQ(fake::files[kSlotB]->size(), 32u);
  EXPECT_EQ(seqOf(kSlotA), 3u);
  EXPECT_EQ(seqOf(kSlotB), 2u);
  reboot();
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(1, 3));
}

// Once both slots exist a page-turn save changes no directory entry: no
// create, truncate, remove or rename. The old scheme did three of those.
TEST_F(ProgressFileTest, SteadyStateSaveTouchesNoDirectoryEntry) {
  ASSERT_TRUE(write(record(1, 1)));
  ASSERT_TRUE(write(record(1, 2)));
  fake::metaOps = 0;
  for (uint8_t p = 3; p < 20; ++p) ASSERT_TRUE(write(record(1, p)));
  EXPECT_EQ(fake::metaOps, 0);
  EXPECT_EQ(fake::files.size(), 2u);
}

TEST_F(ProgressFileTest, SequenceContinuesAfterReboot) {
  ASSERT_TRUE(write(record(1, 1)));
  ASSERT_TRUE(write(record(1, 2)));
  reboot();
  ASSERT_TRUE(write(record(1, 3)));  // must replace slot A (seq 1), not B (seq 2)
  EXPECT_EQ(seqOf(kSlotA), 3u);
  std::vector<uint8_t> got;
  reboot();
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(1, 3));
}

// Power cut part-way through a save: the slot being replaced is torn, the
// other slot still holds the previous good save.
TEST_F(ProgressFileTest, TornSaveFallsBackToPreviousGoodSave) {
  ASSERT_TRUE(write(record(3, 12)));
  ASSERT_TRUE(write(record(3, 13)));
  fake::shortWriteBytes = 11;
  EXPECT_FALSE(write(record(3, 14)));
  reboot();
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(3, 13));
}

// A save that reached the card at full length but with wrong bytes.
TEST_F(ProgressFileTest, CorruptedSaveOfRightLengthFallsBack) {
  ASSERT_TRUE(write(record(3, 12)));
  ASSERT_TRUE(write(record(3, 13)));   // slot B, newest
  (*fake::files[kSlotB])[10] ^= 0x40;  // one flipped bit in the payload
  reboot();
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(3, 12));
}

TEST_F(ProgressFileTest, GarbageInBothSlotsFallsBackToLegacyFile) {
  fake::put(kSlotA, std::vector<uint8_t>(32, 0x41));
  fake::put(kSlotB, std::vector<uint8_t>(32, 0x00));
  fake::put(kFinal, record(6, 6));
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(6, 6));
}

TEST_F(ProgressFileTest, NextSaveAfterTornSaveRepairsTheTornSlot) {
  ASSERT_TRUE(write(record(3, 12)));
  ASSERT_TRUE(write(record(3, 13)));
  fake::shortWriteBytes = 5;
  EXPECT_FALSE(write(record(9, 9)));
  ASSERT_TRUE(write(record(3, 14)));  // goes to the torn slot, keeps slot B intact
  EXPECT_EQ(seqOf(kSlotB), 2u);
  reboot();
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(3, 14));
}

TEST_F(ProgressFileTest, FailedOpenReportsFailureAndKeepsLastSave) {
  ASSERT_TRUE(write(record(3, 12)));
  fake::failOpen = true;
  EXPECT_FALSE(write(record(3, 13)));
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(3, 12));
}

// Review finding 6: write() only fills SdFat's buffer. When the flush to the
// card fails the save must report failure and must not remember the slot as
// the newest; otherwise the next save overwrites the other slot, the only good
// copy, and a torn write there loses both.
TEST_F(ProgressFileTest, FailedFlushReportsFailure) {
  ASSERT_TRUE(write(record(3, 12)));
  fake::failSync = true;
  EXPECT_FALSE(write(record(3, 13)));
  reboot();
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(3, 12));
}

TEST_F(ProgressFileTest, FailedFlushThenTornSaveKeepsLastGoodSave) {
  ASSERT_TRUE(write(record(3, 12)));  // slot A, seq 1
  ASSERT_TRUE(write(record(3, 13)));  // slot B, seq 2 (newest good copy)
  fake::failSync = true;
  EXPECT_FALSE(write(record(3, 14)));  // meant for A, never reached the card
  fake::shortWriteBytes = 5;
  EXPECT_FALSE(write(record(3, 15)));  // must go to A again, never over B
  EXPECT_EQ(seqOf(kSlotB), 2u);
  reboot();
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(3, 13));
}

TEST_F(ProgressFileTest, SaveAfterFailedFlushSucceedsAndWins) {
  ASSERT_TRUE(write(record(3, 12)));
  ASSERT_TRUE(write(record(3, 13)));
  fake::failSync = true;
  EXPECT_FALSE(write(record(3, 14)));
  ASSERT_TRUE(write(record(3, 14)));  // the retry on the next page turn
  reboot();
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(3, 14));
}

TEST_F(ProgressFileTest, OversizedRecordIsRejected) {
  const std::vector<uint8_t> big(17, 1);
  EXPECT_FALSE(write(big));
  EXPECT_TRUE(fake::files.empty());
}

TEST_F(ProgressFileTest, ShortRecordsRoundTrip) {
  ASSERT_TRUE(write({1, 0, 2, 0}));
  std::vector<uint8_t> got;
  EXPECT_EQ(read(got), 4);
  EXPECT_EQ(got, (std::vector<uint8_t>{1, 0, 2, 0}));
}

TEST_F(ProgressFileTest, SequenceWrapStillPicksNewest) {
  ASSERT_TRUE(write(record(1, 1)));
  ASSERT_TRUE(write(record(1, 2)));
  // Rewrite slot A as seq 0xFFFFFFFF and slot B as seq 0 (just wrapped).
  uint8_t rec[32];
  const auto a = record(1, 8), b = record(1, 9);
  ProgressFile::detail::encode(rec, 0xFFFFFFFFu, a.data(), a.size());
  fake::put(kSlotA, {rec, rec + 32});
  ProgressFile::detail::encode(rec, 0u, b.data(), b.size());
  fake::put(kSlotB, {rec, rec + 32});
  reboot();
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(1, 9));
}

// --- Cards written by older firmware (progress.bin + progress.bin.tmp) ---

TEST_F(ProgressFileTest, LegacyFileReadsUntilFirstSave) {
  fake::put(kFinal, record(4, 4));
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(4, 4));
  ASSERT_TRUE(write(record(4, 5)));
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(4, 5));
  // Left alone, so older firmware flashed later still finds a position.
  EXPECT_EQ(*fake::files[kFinal], record(4, 4));
}

// Older firmware cut between "remove old" and "rename new": only the complete
// temp is left.
TEST_F(ProgressFileTest, LegacyCutBetweenRemoveAndRenameKeepsNewPosition) {
  fake::put(kTmp, record(4, 2));
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(4, 2));
  // Promoted: the next open reads progress.bin directly.
  EXPECT_TRUE(fake::has(kFinal));
  EXPECT_FALSE(fake::has(kTmp));
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(4, 2));
}

TEST_F(ProgressFileTest, ReadOnlyCallerDoesNotTouchTheCard) {
  fake::put(kTmp, record(5, 1));
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got, false), 10);
  EXPECT_EQ(got, record(5, 1));
  EXPECT_FALSE(fake::has(kFinal));
  EXPECT_TRUE(fake::has(kTmp));
  EXPECT_EQ(fake::metaOps, 0);
}

TEST_F(ProgressFileTest, LegacyTornTempNextToFinalIsIgnored) {
  fake::put(kFinal, record(3, 12));
  fake::put(kTmp, {0x7F, 0x00, 0x09});
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_EQ(got, record(3, 12));
}

TEST_F(ProgressFileTest, EmptyFinalFallsBackToTemp) {
  fake::put(kFinal, {});
  fake::put(kTmp, record(2, 4));
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got, false), 10);
  EXPECT_EQ(got, record(2, 4));
}

TEST_F(ProgressFileTest, EmptyFinalIsReplacedWhenPromoting) {
  fake::put(kFinal, {});
  fake::put(kTmp, record(2, 4));
  std::vector<uint8_t> got;
  ASSERT_EQ(read(got), 10);
  EXPECT_FALSE(fake::has(kTmp));
  ASSERT_TRUE(fake::has(kFinal));
  EXPECT_EQ(*fake::files[kFinal], record(2, 4));
}

TEST_F(ProgressFileTest, EmptyFinalAndNoTempIsNone) {
  fake::put(kFinal, {});
  std::vector<uint8_t> got;
  EXPECT_EQ(read(got), -1);
}

TEST_F(ProgressFileTest, LegacyFourAndSixByteRecordsStillRead) {
  fake::put(kFinal, {1, 0, 2, 0});
  std::vector<uint8_t> got;
  EXPECT_EQ(read(got), 4);
  fake::put(kFinal, {1, 0, 2, 0, 9, 0});
  EXPECT_EQ(read(got), 6);
}

}  // namespace
