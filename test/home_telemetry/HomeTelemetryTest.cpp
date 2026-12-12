#include <gtest/gtest.h>

#include <cstring>
#include <string>

#include "components/HomeTelemetry.h"

namespace {

// HUD_10 ShareTechMono averages ~11.15 px/char on the 480 px panel (maxWidth = 448 px -> ~40 chars).
int mono11(const char* s) { return static_cast<int>(std::strlen(s) * 11); }

std::string fmtHome(int books, int done, int streak, int maxW = 448) {
  char buf[96];
  HomeTelemetry::formatHome(buf, sizeof(buf), books, done, streak, maxW, mono11);
  return buf;
}

std::string fmtLib(int books, int done, int maxW = 448) {
  char buf[96];
  HomeTelemetry::formatLibrary(buf, sizeof(buf), books, done, maxW, mono11);
  return buf;
}

TEST(HomeTelemetry, EmptyLibraryIsNamedNotPadded) { EXPECT_EQ(fmtHome(0, 0, 0), "NO BOOKS"); }

TEST(HomeTelemetry, UnfinishedLibraryWithStreakKeepsCanonicalSpacing) {
  EXPECT_EQ(fmtHome(12, 0, 12), "12 BOOKS  //  STREAK 12D");
}

TEST(HomeTelemetry, FinishedWithoutStreakKeepsCanonicalSpacing) {
  EXPECT_EQ(fmtHome(12, 2, 0), "12 BOOKS  //  2 FINISHED");
}

TEST(HomeTelemetry, FinishedAndStreakStepDownWithoutTruncating) {
  const std::string line = fmtHome(1, 1, 1);
  EXPECT_LE(mono11(line.c_str()), 448);
  EXPECT_EQ(line.find("..."), std::string::npos);
  EXPECT_NE(line.find("1 BOOK"), std::string::npos);
  EXPECT_NE(line.find("1 FINISHED"), std::string::npos);
  EXPECT_NE(line.find("1D"), std::string::npos);
}

TEST(HomeTelemetry, LargeCountsNeverOverflow448px) {
  for (int books : {1, 12, 120}) {
    for (int done : {1, 10, 99}) {
      for (int streak : {1, 12, 365}) {
        const std::string line = fmtHome(books, done, streak, 448);
        EXPECT_LE(mono11(line.c_str()), 448) << line;
        EXPECT_EQ(line.find("..."), std::string::npos) << line;
      }
    }
  }
}

TEST(HomeTelemetry, LibraryStripStepsDownForLargeCounts) {
  EXPECT_EQ(fmtLib(12, 2), "12 BOOKS  //  2 FINISHED");
  const std::string large = fmtLib(120, 99, 448);
  EXPECT_LE(mono11(large.c_str()), 448);
  EXPECT_NE(large.find("120"), std::string::npos);
  EXPECT_NE(large.find("99"), std::string::npos);
}

// One battery level per page: the header draws it, so no strip under it may repeat it.
TEST(HomeTelemetry, StripNeverRepeatsTheBattery) {
  for (int books : {0, 1, 12, 120}) {
    for (int done : {0, 2}) {
      for (int streak : {0, 5}) {
        EXPECT_EQ(fmtHome(books, done, streak).find("BAT"), std::string::npos);
        EXPECT_EQ(fmtHome(books, done, streak).find('%'), std::string::npos);
        EXPECT_EQ(fmtLib(books, done).find("BAT"), std::string::npos);
        EXPECT_EQ(fmtLib(books, done).find('%'), std::string::npos);
      }
    }
  }
}

TEST(HomeTelemetry, StreakWithoutBooksHasNoLeadingSeparator) {
  EXPECT_EQ(fmtHome(0, 0, 4), "STREAK 4D");
  EXPECT_EQ(fmtHome(0, 3, 4), "3 FINISHED  //  STREAK 4D");
}

}  // namespace
