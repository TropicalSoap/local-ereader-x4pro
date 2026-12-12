#include <gtest/gtest.h>

#include <algorithm>
#include <string>

#include "components/ChapterKicker.h"

namespace {

std::string norm(const char* s, size_t n = 96) {
  char buf[96];
  ChapterKicker::normalize(s, buf, n);
  return buf;
}

TEST(ChapterKicker, UppercasesAsciiAndCollapsesWhitespace) {
  EXPECT_EQ(norm("  Chapter 1:\n\tAn  Unexpected Party "), "CHAPTER 1: AN UNEXPECTED PARTY");
  EXPECT_EQ(norm("The Last of the Bennets"), "THE LAST OF THE BENNETS");
}

TEST(ChapterKicker, UppercasesLatinLettersTheHudFontHas) {
  EXPECT_EQ(norm("Caf\xC3\xA9 \xC3\xA0 \xC3\xA7"
                 "a"),
            "CAF\xC3\x89 \xC3\x80 \xC3\x87"
            "A");  // é à ç
  EXPECT_EQ(norm("\xC3\xBF \xC5\x93 \xC5\xA1 \xC5\xBE \xC5\x82"), "\xC5\xB8 \xC5\x92 \xC5\xA0 \xC5\xBD \xC5\x81");
  // ÷ and ß have no single upper-case glyph: unchanged.
  EXPECT_EQ(norm("\xC3\xB7\xC3\x9F"), "\xC3\xB7\xC3\x9F");
}

TEST(ChapterKicker, LeavesOtherScriptsAlone) {
  EXPECT_EQ(norm("\xE7\xAC\xAC\xE4\xB8\x80"), "\xE7\xAC\xAC\xE4\xB8\x80");
}

TEST(ChapterKicker, EmptyAndBlankTitlesAreEmpty) {
  EXPECT_EQ(norm(""), "");
  EXPECT_EQ(norm(" \n\t "), "");
  char buf[8] = "x";
  EXPECT_EQ(ChapterKicker::normalize(nullptr, buf, sizeof(buf)), 0u);
  EXPECT_STREQ(buf, "");
}

TEST(ChapterKicker, TruncationNeverSplitsAUtf8Sequence) {
  // Buffer of 6 holds 5 bytes: "AB" + "É" fits, the next "É" does not, whole.
  EXPECT_EQ(norm("ab\xC3\xA9\xC3\xA9", 6), "AB\xC3\x89");
  // A 3-byte sequence cut after two bytes is dropped whole.
  EXPECT_EQ(norm("abc\xE2\x80\x94", 6), "ABC");
}

TEST(ChapterKicker, SplitKeepsBothWhenTheyFit) {
  const auto s = ChapterKicker::split(430, 95, 160, 20, 180, 240);
  EXPECT_EQ(s.leftMax, 95);
  EXPECT_EQ(s.bookMax, 160);
}

TEST(ChapterKicker, SplitMatchesOldBookCapForShortKicker) {
  // "CHAPTER 1" plus a long book title: book is cut at half the screen, as before.
  const auto s = ChapterKicker::split(430, 95, 600, 20, 180, 240);
  EXPECT_EQ(s.leftMax, 95);
  EXPECT_EQ(s.bookMax, 240);
}

TEST(ChapterKicker, WholeChapterKeepsBookWhenEnoughIsLeft) {
  // A 13-letter kicker (180 px) leaves 230 px: the book is cut there.
  const auto s = ChapterKicker::split(430, 180, 600, 20, 180, 240);
  EXPECT_EQ(s.leftMax, 180);
  EXPECT_EQ(s.bookMax, 230);
}

TEST(ChapterKicker, LongChapterTakesTheLineInsteadOfTwoStubs) {
  // "THE POOL OF TEARS" (234 px) would leave a 176 px stub ("Alice's A...").
  const auto s = ChapterKicker::split(430, 234, 600, 20, 180, 240);
  EXPECT_EQ(s.leftMax, 430);
  EXPECT_EQ(s.bookMax, 0);
}

TEST(ChapterKicker, ShortBookTitleStaysWhenItFitsWhole) {
  const auto s = ChapterKicker::split(430, 300, 60, 20, 180, 240);
  EXPECT_EQ(s.leftMax, 300);
  EXPECT_EQ(s.bookMax, 60);
}

TEST(ChapterKicker, NoBookTitleGivesChapterTheWholeLine) {
  const auto s = ChapterKicker::split(430, 700, 0, 20, 180, 240);
  EXPECT_EQ(s.leftMax, 430);
  EXPECT_EQ(s.bookMax, 0);
}

TEST(ChapterKicker, SplitNeverOverflowsTheLine) {
  for (int left = 0; left <= 900; left += 7) {
    for (int book = 1; book <= 900; book += 11) {
      const auto s = ChapterKicker::split(430, left, book, 20, 180, 240);
      const int used = std::min(left, s.leftMax) + (s.bookMax > 0 ? 20 + s.bookMax : 0);
      ASSERT_LE(used, 430) << left << " " << book;
      ASSERT_LE(s.bookMax, std::min(book, 240));
    }
  }
}

}  // namespace
