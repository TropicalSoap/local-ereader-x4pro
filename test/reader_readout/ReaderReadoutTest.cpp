#include <gtest/gtest.h>

#include <string>

#include "components/ReaderReadout.h"

namespace {

// HUD10 is Share Tech Mono 10: every glyph advances 180/16 = 11.25 px.
int hud10Width(const char* s) {
  int cps = 0;
  for (const char* p = s; *p; ++p) {
    if ((static_cast<unsigned char>(*p) & 0xC0) != 0x80) ++cps;
  }
  return (cps * 180 + 8) / 16;
}

// Room the foot band leaves with the battery, "100%" beside it and "100%" on
// the right (the widest case), as AureliusHud::readerFootCenterRoom measures it.
int roomFor(int screenWidth) {
  const int pct = hud10Width("100%");
  return ReaderReadout::centerRoom(screenWidth, 16 + 26 + pct, screenWidth - 16 - pct, 8);
}
const int kPortrait = roomFor(480);
const int kLandscape = roomFor(800);

std::string foot(int chapter, int chapterCount, int page, int pageCount, bool showPages, int minutes,
                 int room = 10000) {
  char buf[80];
  ReaderReadout::formatFootCenter(buf, sizeof(buf), chapter, chapterCount, page, pageCount, showPages, minutes, room,
                                  hud10Width);
  return buf;
}

const char* kDot = " \xC2\xB7 ";

TEST(ReaderReadout, FullReadoutWhenItFits) {
  EXPECT_EQ(foot(3, 12, 4, 20, true, 95), std::string("CH 3 OF 12") + kDot + "4/20" + kDot + "~95M LEFT");
}

TEST(ReaderReadout, PortraitDropsThePageBeforeTheTime) {
  const std::string s = foot(12, 34, 123, 456, true, 999, kPortrait);
  EXPECT_EQ(s, std::string("CH 12 OF 34") + kDot + "~999M LEFT");
  EXPECT_LE(hud10Width(s.c_str()), kPortrait);
}

TEST(ReaderReadout, LandscapeKeepsEverything) {
  const std::string s = foot(12, 34, 123, 456, true, 999, kLandscape);
  EXPECT_EQ(s, std::string("CH 12 OF 34") + kDot + "123/456" + kDot + "~999M LEFT");
  EXPECT_LE(hud10Width(s.c_str()), kLandscape);
}

TEST(ReaderReadout, NeverWiderThanTheRoom) {
  for (int room : {0, 40, 90, 120, 200, kPortrait, kLandscape}) {
    for (int minutes : {-1, 1, 59, 1234, 99999}) {
      const std::string s = foot(123, 456, 789, 999, true, minutes, room);
      EXPECT_LE(hud10Width(s.c_str()), room) << room << " " << s;
    }
  }
}

TEST(ReaderReadout, PortraitRoomIsSane) {
  EXPECT_GT(kPortrait, 250);
  EXPECT_LT(kPortrait, 480 - 2 * (16 + 26));
}

TEST(ReaderReadout, ChapterOnlyWhenPagesHiddenAndNoTime) { EXPECT_EQ(foot(3, 12, 4, 20, false, -1), "CH 3 OF 12"); }

TEST(ReaderReadout, UnknownChapterKeepsThePageReadout) {
  EXPECT_EQ(foot(0, 12, 4, 20, true, -1), "4/20");
  EXPECT_EQ(foot(13, 12, 4, 20, true, -1), "4/20");
  EXPECT_EQ(foot(1, 0, 4, 20, true, 7), std::string("4/20") + kDot + "~7M LEFT");
}

TEST(ReaderReadout, NothingKnownIsEmpty) { EXPECT_EQ(foot(0, 0, 4, 20, false, 0), ""); }

TEST(ReaderReadout, UnknownPageTotalFallsBackToThePage) {
  EXPECT_EQ(foot(2, 9, 5, 0, true, -1), std::string("CH 2 OF 9") + kDot + "5/5");
}

TEST(ReaderReadout, TruncatesSafely) {
  char buf[6];
  ReaderReadout::formatFootCenter(buf, sizeof(buf), 3, 12, 4, 20, true, 5, 10000, hud10Width);
  EXPECT_EQ(std::string(buf), "CH 3 ");
  ReaderReadout::formatFootCenter(nullptr, 8, 3, 12, 4, 20, true, 5, 10000, hud10Width);  // no crash
}

TEST(ReaderReadout, MinutesAt1250CharsPerMinuteRoundUp) {
  EXPECT_EQ(ReaderReadout::minutesForChars(0), 0u);
  EXPECT_EQ(ReaderReadout::minutesForChars(1), 1u);
  EXPECT_EQ(ReaderReadout::minutesForChars(1250), 1u);
  EXPECT_EQ(ReaderReadout::minutesForChars(1251), 2u);
  EXPECT_EQ(ReaderReadout::minutesForChars(125000), 100u);
}

TEST(ReaderReadout, CalibrationNeedsEnoughText) {
  constexpr float fb = ReaderReadout::kDefaultCharsPerByte;
  EXPECT_FLOAT_EQ(ReaderReadout::calibrateCharsPerByte(1999, 0.5f, 4000, fb), fb);
  EXPECT_FLOAT_EQ(ReaderReadout::calibrateCharsPerByte(4000, 0.0f, 8000, fb), fb);
  EXPECT_FLOAT_EQ(ReaderReadout::calibrateCharsPerByte(4000, 0.5f, 0, fb), fb);
  EXPECT_FLOAT_EQ(ReaderReadout::calibrateCharsPerByte(4000, 1.5f, 8000, fb), fb);
  // 4000 chars at half of a 10000-byte chapter: 0.8 chars per byte.
  EXPECT_FLOAT_EQ(ReaderReadout::calibrateCharsPerByte(4000, 0.5f, 10000, fb), 0.8f);
}

TEST(ReaderReadout, CalibrationRejectsNonsenseRatios) {
  constexpr float fb = 0.6f;
  EXPECT_FLOAT_EQ(ReaderReadout::calibrateCharsPerByte(2000, 0.5f, 1000, fb), fb);    // 4.0: too high
  EXPECT_FLOAT_EQ(ReaderReadout::calibrateCharsPerByte(2000, 1.0f, 100000, fb), fb);  // 0.02: too low
}

TEST(ReaderReadout, BookCharsLeft) {
  EXPECT_EQ(ReaderReadout::bookCharsLeft(0.25f, 1000000, 0.8f), 600000u);
  EXPECT_EQ(ReaderReadout::bookCharsLeft(0.0f, 1000, 1.0f), 1000u);
  EXPECT_EQ(ReaderReadout::bookCharsLeft(-0.5f, 1000, 1.0f), 1000u);
  EXPECT_EQ(ReaderReadout::bookCharsLeft(1.0f, 1000000, 0.8f), 0u);
  EXPECT_EQ(ReaderReadout::bookCharsLeft(0.5f, 0, 0.8f), 0u);
  EXPECT_EQ(ReaderReadout::bookCharsLeft(0.5f, 1000, 0.0f), 0u);
  // A 300 KB novel, half read, default ratio: 105000 chars, 84 minutes.
  EXPECT_EQ(ReaderReadout::minutesForChars(ReaderReadout::bookCharsLeft(0.5f, 300000, 0.7f)), 84u);
}

}  // namespace
