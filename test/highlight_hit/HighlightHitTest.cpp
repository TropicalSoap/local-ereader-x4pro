#include <gtest/gtest.h>

#include "util/HighlightSpan.h"

TEST(HighlightHitTest, PointInsideReturnsQuoteIndex) {
  const HighlightSpan spans[] = {{3, 4, 10, 20, 30, 12}};
  EXPECT_EQ(pickHighlightQuote(spans, 1, 10, 20), 3);
  EXPECT_EQ(pickHighlightQuote(spans, 1, 25, 26), 3);
  EXPECT_EQ(pickHighlightQuote(spans, 1, 39, 31), 3);
}

TEST(HighlightHitTest, PointOutsideReturnsMinusOne) {
  const HighlightSpan spans[] = {{1, 2, 10, 20, 30, 12}};
  EXPECT_EQ(pickHighlightQuote(spans, 1, 9, 26), -1);
  EXPECT_EQ(pickHighlightQuote(spans, 1, 25, 19), -1);
  EXPECT_EQ(pickHighlightQuote(spans, 1, 50, 26), -1);
  EXPECT_EQ(pickHighlightQuote(spans, 0, 25, 26), -1);
}

TEST(HighlightHitTest, RightAndBottomEdgesAreOutside) {
  const HighlightSpan spans[] = {{7, 5, 10, 20, 30, 12}};
  EXPECT_EQ(pickHighlightQuote(spans, 1, 40, 26), -1);
  EXPECT_EQ(pickHighlightQuote(spans, 1, 25, 32), -1);
  EXPECT_EQ(pickHighlightQuote(spans, 1, 40, 32), -1);
  EXPECT_EQ(pickHighlightQuote(spans, 1, 39, 31), 7);
}

TEST(HighlightHitTest, OverlapFewerWordsWins) {
  const HighlightSpan spans[] = {
      {1, 20, 0, 0, 100, 40},
      {4, 3, 10, 10, 20, 10},
  };
  EXPECT_EQ(pickHighlightQuote(spans, 2, 15, 15), 4);
  EXPECT_EQ(pickHighlightQuote(spans, 2, 5, 5), 1);
}

TEST(HighlightHitTest, EqualWordCountKeepsSmallerQuoteIndex) {
  const HighlightSpan spans[] = {
      {8, 5, 0, 0, 50, 20},
      {2, 5, 0, 0, 50, 20},
  };
  EXPECT_EQ(pickHighlightQuote(spans, 2, 5, 5), 2);
}

TEST(HighlightHitTest, NonPositiveWidthIsIgnored) {
  const HighlightSpan spans[] = {
      {1, 1, 0, 0, 0, 10},
      {2, 1, 0, 0, -4, 10},
      {3, 1, 0, 0, 10, 0},
      {4, 1, 0, 0, 10, -2},
  };
  EXPECT_EQ(pickHighlightQuote(spans, 4, 1, 1), -1);

  const HighlightSpan withValid[] = {
      {1, 1, 0, 0, 0, 10},
      {9, 4, 0, 0, 10, 10},
  };
  EXPECT_EQ(pickHighlightQuote(withValid, 2, 1, 1), 9);
}
