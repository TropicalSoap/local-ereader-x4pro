#include <gtest/gtest.h>

#include "ReadingCalendar.h"

TEST(ReadingCalendar, PackUnpack) {
  const uint32_t ymd = ReadingCalendar::packYmd(2026, 9, 14);
  EXPECT_EQ(ymd, 20260914u);
  uint16_t y = 0;
  uint8_t m = 0, d = 0;
  ReadingCalendar::unpackYmd(ymd, y, m, d);
  EXPECT_EQ(y, 2026);
  EXPECT_EQ(m, 9);
  EXPECT_EQ(d, 14);
}

TEST(ReadingCalendar, YearGate) {
  EXPECT_FALSE(ReadingCalendar::yearIsSane(2000));
  EXPECT_TRUE(ReadingCalendar::yearIsSane(2024));
  EXPECT_TRUE(ReadingCalendar::yearIsSane(2026));
  EXPECT_FALSE(ReadingCalendar::yearIsSane(2100));
}

TEST(ReadingCalendar, DaysBetweenAndAdd) {
  const uint32_t a = ReadingCalendar::packYmd(2026, 9, 14);
  const uint32_t b = ReadingCalendar::packYmd(2026, 9, 24);
  EXPECT_EQ(ReadingCalendar::daysBetween(a, b), 10);
  EXPECT_EQ(ReadingCalendar::addDays(a, 10), b);
  EXPECT_EQ(ReadingCalendar::addDays(ReadingCalendar::packYmd(2026, 12, 31), 1), ReadingCalendar::packYmd(2027, 1, 1));
}

TEST(ReadingCalendar, UtcOffsetCrossesMidnight) {
  uint32_t ymd = 0;
  ASSERT_TRUE(ReadingCalendar::applyOffsetMinutes(2026, 9, 14, 23, 30, 60, ymd));
  EXPECT_EQ(ymd, ReadingCalendar::packYmd(2026, 9, 15));
  ASSERT_TRUE(ReadingCalendar::applyOffsetMinutes(2026, 9, 14, 0, 15, -60, ymd));
  EXPECT_EQ(ymd, ReadingCalendar::packYmd(2026, 9, 13));
}

TEST(ReadingCalendar, OffsetRejectsNonsenseYear) {
  uint32_t ymd = 0;
  EXPECT_FALSE(ReadingCalendar::applyOffsetMinutes(1999, 1, 1, 12, 0, 0, ymd));
}

TEST(ReadingCalendar, WeekdaySunday0) {
  // 2026-09-13 is Sunday.
  EXPECT_EQ(ReadingCalendar::weekdaySunday0(ReadingCalendar::packYmd(2026, 9, 13)), 0);
  EXPECT_EQ(ReadingCalendar::weekdaySunday0(ReadingCalendar::packYmd(1970, 1, 1)), 4);
}

TEST(ReadingCalendar, MonthSpanSeptember2026) {
  const auto span = ReadingCalendar::monthSpan(ReadingCalendar::packYmd(2026, 9, 14));
  EXPECT_EQ(span.monthFirst, ReadingCalendar::packYmd(2026, 9, 1));
  EXPECT_EQ(span.monthLast, ReadingCalendar::packYmd(2026, 9, 30));
  EXPECT_EQ(span.firstSunday, ReadingCalendar::packYmd(2026, 8, 30));
  EXPECT_EQ(span.weeks, 5);
}

TEST(ReadingCalendar, MonthSpanAugust2026SixWeeks) {
  const auto span = ReadingCalendar::monthSpan(ReadingCalendar::packYmd(2026, 8, 1));
  EXPECT_EQ(span.monthFirst, ReadingCalendar::packYmd(2026, 8, 1));
  EXPECT_EQ(span.monthLast, ReadingCalendar::packYmd(2026, 8, 31));
  EXPECT_EQ(span.firstSunday, ReadingCalendar::packYmd(2026, 7, 26));
  EXPECT_EQ(span.weeks, 6);
}

TEST(ReadingCalendar, MonthSpanFebruary2027) {
  const auto span = ReadingCalendar::monthSpan(ReadingCalendar::packYmd(2027, 2, 10));
  EXPECT_EQ(span.monthFirst, ReadingCalendar::packYmd(2027, 2, 1));
  EXPECT_EQ(span.monthLast, ReadingCalendar::packYmd(2027, 2, 28));
  EXPECT_EQ(span.weeks, 5);
}

TEST(ReadingCalendar, IntensityAndPace) {
  EXPECT_EQ(ReadingCalendar::intensity(0), 0);
  EXPECT_EQ(ReadingCalendar::intensity(1), 1);
  EXPECT_EQ(ReadingCalendar::intensity(4), 1);
  EXPECT_EQ(ReadingCalendar::intensity(5), 2);
  EXPECT_EQ(ReadingCalendar::intensity(30), 4);
  EXPECT_EQ(ReadingCalendar::pagesPerDay(100, 10), 10u);
  EXPECT_EQ(ReadingCalendar::pagesPerDay(101, 10), 11u);
  EXPECT_EQ(ReadingCalendar::pagesPerDay(5, 0), 5u);
}

TEST(ReadingCalendar, DailyPaceUnsnapped) {
  const uint32_t today = ReadingCalendar::packYmd(2026, 9, 14);
  const auto none = ReadingCalendar::dailyPace(false, 100, 0, 0, 0, today, 10);
  EXPECT_EQ(none.need, 0u);
  EXPECT_EQ(none.done, 0u);
  EXPECT_EQ(none.remaining, 0u);
  EXPECT_FALSE(none.hasEstimate);

  const auto preview = ReadingCalendar::dailyPace(true, 100, 0, 0, 0, today, 10);
  EXPECT_EQ(preview.need, 10u);
  EXPECT_EQ(preview.done, 0u);
  EXPECT_EQ(preview.remaining, 10u);
  EXPECT_TRUE(preview.hasEstimate);

  const auto overdue = ReadingCalendar::dailyPace(true, 7, 0, 0, 0, today, 0);
  EXPECT_EQ(overdue.need, 7u);
  EXPECT_EQ(overdue.remaining, 7u);
}

TEST(ReadingCalendar, ApplyTurnPlusForwardMinusBack) {
  EXPECT_EQ(ReadingCalendar::applyTurn(0, ReadingCalendar::TurnDir::Forward), 1u);
  EXPECT_EQ(ReadingCalendar::applyTurn(2, ReadingCalendar::TurnDir::Back), 1u);
  EXPECT_EQ(ReadingCalendar::applyTurn(0, ReadingCalendar::TurnDir::Back), 0u);
  uint32_t n = 0;
  n = ReadingCalendar::applyTurn(n, ReadingCalendar::TurnDir::Forward);
  n = ReadingCalendar::applyTurn(n, ReadingCalendar::TurnDir::Forward);
  n = ReadingCalendar::applyTurn(n, ReadingCalendar::TurnDir::Back);
  n = ReadingCalendar::applyTurn(n, ReadingCalendar::TurnDir::Back);
  EXPECT_EQ(n, 0u);
  const uint32_t today = ReadingCalendar::packYmd(2026, 9, 14);
  const auto afterFwd = ReadingCalendar::dailyPace(true, 98, 10, 2, today, today, 10);
  EXPECT_EQ(afterFwd.remaining, 8u);
  const auto afterBack = ReadingCalendar::dailyPace(true, 100, 10, 0, today, today, 10);
  EXPECT_EQ(afterBack.remaining, 10u);
}

TEST(ReadingCalendar, DailyPaceTurnsAreDone) {
  const uint32_t today = ReadingCalendar::packYmd(2026, 9, 14);
  const auto pace = ReadingCalendar::dailyPace(true, 80, 10, 3, today, today, 10);
  EXPECT_EQ(pace.need, 10u);
  EXPECT_EQ(pace.done, 3u);
  EXPECT_EQ(pace.remaining, 7u);
  EXPECT_TRUE(pace.hasEstimate);
}

TEST(ReadingCalendar, DailyPaceJumpDoesNotFillRemaining) {
  const uint32_t today = ReadingCalendar::packYmd(2026, 9, 14);
  const auto skipFwd = ReadingCalendar::dailyPace(true, 20, 10, 0, today, today, 10);
  EXPECT_EQ(skipFwd.need, 10u);
  EXPECT_EQ(skipFwd.done, 0u);
  EXPECT_EQ(skipFwd.remaining, 10u);
  const auto skipBack = ReadingCalendar::dailyPace(true, 100, 10, 0, today, today, 10);
  EXPECT_EQ(skipBack.need, 10u);
  EXPECT_EQ(skipBack.done, 0u);
  EXPECT_EQ(skipBack.remaining, 10u);
}

TEST(ReadingCalendar, DailyPaceRemainingZeroWhenDoneMeetsNeed) {
  const uint32_t today = ReadingCalendar::packYmd(2026, 9, 14);
  const auto exact = ReadingCalendar::dailyPace(true, 90, 10, 10, today, today, 10);
  EXPECT_EQ(exact.done, 10u);
  EXPECT_EQ(exact.remaining, 0u);
  const auto over = ReadingCalendar::dailyPace(true, 80, 10, 20, today, today, 10);
  EXPECT_EQ(over.done, 20u);
  EXPECT_EQ(over.remaining, 0u);
}

TEST(ReadingCalendar, DailyPaceFreezeStaysPut) {
  const uint32_t today = ReadingCalendar::packYmd(2026, 9, 14);
  const uint32_t frozenNeed = 10;
  const auto afterDrop = ReadingCalendar::dailyPace(true, 50, frozenNeed, 3, today, today, 10);
  EXPECT_EQ(afterDrop.need, frozenNeed);
  EXPECT_EQ(afterDrop.done, 3u);
  EXPECT_EQ(afterDrop.remaining, 7u);
  EXPECT_NE(afterDrop.need, ReadingCalendar::pagesPerDay(50, 10));
}

TEST(ReadingCalendar, DailyPaceStaleTurnsDoNotFillPreview) {
  const uint32_t yesterday = ReadingCalendar::packYmd(2026, 9, 13);
  const uint32_t today = ReadingCalendar::packYmd(2026, 9, 14);
  const auto pace = ReadingCalendar::dailyPace(true, 100, 10, 9, yesterday, today, 10);
  EXPECT_EQ(pace.need, 10u);
  EXPECT_EQ(pace.done, 0u);
  EXPECT_EQ(pace.remaining, 10u);
}

TEST(ReadingCalendar, SnapGoalDayZerosTurns) {
  const uint32_t today = ReadingCalendar::packYmd(2026, 9, 14);
  ReadingCalendar::GoalDaySnap prev;
  prev.turnsDone = 7;
  prev.needAtDayStart = 4;
  prev.dayStartYmd = ReadingCalendar::packYmd(2026, 9, 13);
  const auto snap = ReadingCalendar::snapGoalDay(prev, 100, today, 10);
  EXPECT_EQ(snap.pagesLeftAtDayStart, 100u);
  EXPECT_EQ(snap.needAtDayStart, 10u);
  EXPECT_EQ(snap.dayStartYmd, today);
  EXPECT_EQ(snap.turnsDone, 0u);
}

TEST(ReadingCalendar, SnapGoalDayIdempotent) {
  const uint32_t today = ReadingCalendar::packYmd(2026, 9, 14);
  ReadingCalendar::GoalDaySnap first;
  first.pagesLeftAtDayStart = 100;
  first.needAtDayStart = 10;
  first.dayStartYmd = today;
  first.turnsDone = 3;
  const auto again = ReadingCalendar::snapGoalDay(first, 20, today, 10);
  EXPECT_EQ(again.pagesLeftAtDayStart, 100u);
  EXPECT_EQ(again.needAtDayStart, 10u);
  EXPECT_EQ(again.turnsDone, 3u);
  EXPECT_EQ(again.dayStartYmd, today);
}

TEST(ReadingCalendar, MissedDaysRaiseDailyNeed) {
  EXPECT_EQ(ReadingCalendar::pagesPerDay(100, 10), 10u);
  EXPECT_EQ(ReadingCalendar::pagesPerDay(100, 5), 20u);

  const uint32_t start = ReadingCalendar::packYmd(2026, 9, 14);
  const uint32_t later = ReadingCalendar::packYmd(2026, 9, 19);
  const auto first = ReadingCalendar::dailyPace(true, 100, 0, 0, 0, start, 10);
  EXPECT_EQ(first.need, 10u);
  EXPECT_EQ(first.remaining, 10u);

  const auto afterSkip = ReadingCalendar::dailyPace(true, 100, 0, 0, start, later, 5);
  EXPECT_EQ(afterSkip.need, 20u);
  EXPECT_EQ(afterSkip.done, 0u);
  EXPECT_EQ(afterSkip.remaining, 20u);

  const auto sameDay = ReadingCalendar::dailyPace(true, 100, 10, 0, start, start, 5);
  EXPECT_EQ(sameDay.need, 10u);
  EXPECT_EQ(sameDay.remaining, 10u);
}

TEST(ReadingCalendar, ClampCivilDateFeb31AndYearGates) {
  uint16_t year = 2026;
  uint8_t month = 2, day = 31;
  ReadingCalendar::clampCivilDate(year, month, day);
  EXPECT_EQ(year, 2026);
  EXPECT_EQ(month, 2);
  EXPECT_EQ(day, 28);

  year = 2000;
  month = 13;
  day = 0;
  ReadingCalendar::clampCivilDate(year, month, day);
  EXPECT_EQ(year, ReadingCalendar::kMinSaneYear);
  EXPECT_EQ(month, 12);
  EXPECT_EQ(day, 1);

  year = 2026;
  month = 13;
  day = 31;
  ReadingCalendar::clampCivilDate(year, month, day);
  EXPECT_EQ(month, 12);
  EXPECT_EQ(day, 31);

  year = 2200;
  month = 1;
  day = 1;
  ReadingCalendar::clampCivilDate(year, month, day);
  EXPECT_EQ(year, ReadingCalendar::kMaxSaneYear);
}

TEST(ReadingCalendar, StepDateFieldWrapsMonthAndDay) {
  uint16_t year = 2026;
  uint8_t month = 12, day = 31;
  ReadingCalendar::stepDateField(year, month, day, ReadingCalendar::DateField::Month, 1);
  EXPECT_EQ(year, 2026);
  EXPECT_EQ(month, 1);
  EXPECT_EQ(day, 31);

  year = 2026;
  month = 1;
  day = 1;
  ReadingCalendar::stepDateField(year, month, day, ReadingCalendar::DateField::Month, -1);
  EXPECT_EQ(month, 12);
  EXPECT_EQ(day, 1);

  year = 2026;
  month = 9;
  day = 30;
  ReadingCalendar::stepDateField(year, month, day, ReadingCalendar::DateField::Day, 1);
  EXPECT_EQ(day, 1);

  year = 2026;
  month = 9;
  day = 1;
  ReadingCalendar::stepDateField(year, month, day, ReadingCalendar::DateField::Day, -1);
  EXPECT_EQ(day, 30);

  year = 2026;
  month = 1;
  day = 31;
  ReadingCalendar::stepDateField(year, month, day, ReadingCalendar::DateField::Month, 1);
  EXPECT_EQ(month, 2);
  EXPECT_EQ(day, 28);

  year = ReadingCalendar::kMinSaneYear;
  month = 1;
  day = 1;
  ReadingCalendar::stepDateField(year, month, day, ReadingCalendar::DateField::Year, -1);
  EXPECT_EQ(year, ReadingCalendar::kMinSaneYear);

  year = ReadingCalendar::kMaxSaneYear;
  ReadingCalendar::stepDateField(year, month, day, ReadingCalendar::DateField::Year, 1);
  EXPECT_EQ(year, ReadingCalendar::kMaxSaneYear);
}

TEST(ReadingCalendar, YmdIsSane) {
  EXPECT_FALSE(ReadingCalendar::ymdIsSane(20261399u));
  EXPECT_TRUE(ReadingCalendar::ymdIsSane(20260914u));
  EXPECT_FALSE(ReadingCalendar::ymdIsSane(20260231u));
  EXPECT_FALSE(ReadingCalendar::ymdIsSane(20000101u));
}

TEST(ReadingCalendar, DigitPushAndParse) {
  ReadingCalendar::DigitBuffer buf;
  ReadingCalendar::beginField(buf, ReadingCalendar::DateField::Month);
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 0));
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 9));
  uint16_t parsed = 0;
  ASSERT_TRUE(ReadingCalendar::parseDigits(buf, parsed));
  EXPECT_EQ(parsed, 9);
}

TEST(ReadingCalendar, DigitRejectsTenAndOverflow) {
  ReadingCalendar::DigitBuffer buf;
  ReadingCalendar::beginField(buf, ReadingCalendar::DateField::Month);
  EXPECT_FALSE(ReadingCalendar::pushDigit(buf, 10));
  EXPECT_EQ(buf.filled, 0);
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 1));
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 2));
  EXPECT_FALSE(ReadingCalendar::pushDigit(buf, 3));
  EXPECT_EQ(buf.filled, 2);
  EXPECT_EQ(buf.digits[0], 1);
  EXPECT_EQ(buf.digits[1], 2);
}

TEST(ReadingCalendar, CommitPartialMonth) {
  ReadingCalendar::CivilDate d = ReadingCalendar::civilFromYmd(20260914);
  ReadingCalendar::DigitBuffer buf;
  ReadingCalendar::beginField(buf, ReadingCalendar::DateField::Month);
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 2));
  d = ReadingCalendar::commitBuffer(d, ReadingCalendar::DateField::Month, buf, 20260101u);
  EXPECT_EQ(d.year, 2026);
  EXPECT_EQ(d.month, 2);
  EXPECT_EQ(d.day, 14);
  EXPECT_EQ(ReadingCalendar::packYmd(d), 20260214u);
}

TEST(ReadingCalendar, CommitEmptyKeepsDate) {
  const ReadingCalendar::CivilDate d = ReadingCalendar::civilFromYmd(20260914);
  ReadingCalendar::DigitBuffer buf;
  ReadingCalendar::beginField(buf, ReadingCalendar::DateField::Month);
  const auto out = ReadingCalendar::commitBuffer(d, ReadingCalendar::DateField::Month, buf, 20260101u);
  EXPECT_EQ(ReadingCalendar::packYmd(out), 20260914u);
}

TEST(ReadingCalendar, CommitFeb31Clamps) {
  ReadingCalendar::CivilDate d = ReadingCalendar::civilFromYmd(20260214);
  ReadingCalendar::DigitBuffer buf;
  ReadingCalendar::beginField(buf, ReadingCalendar::DateField::Day);
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 3));
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 1));
  d = ReadingCalendar::commitBuffer(d, ReadingCalendar::DateField::Day, buf, 0);
  EXPECT_EQ(d.year, 2026);
  EXPECT_EQ(d.month, 2);
  EXPECT_EQ(d.day, 28);
}

TEST(ReadingCalendar, CommitBeforeMinYmdFloors) {
  ReadingCalendar::CivilDate d = ReadingCalendar::civilFromYmd(20260914);
  ReadingCalendar::DigitBuffer buf;
  ReadingCalendar::beginField(buf, ReadingCalendar::DateField::Year);
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 2));
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 0));
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 2));
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 5));
  d = ReadingCalendar::commitBuffer(d, ReadingCalendar::DateField::Year, buf, 20260914u);
  EXPECT_EQ(ReadingCalendar::packYmd(d), 20260914u);
}

TEST(ReadingCalendar, CommitIdempotent) {
  ReadingCalendar::CivilDate d = ReadingCalendar::civilFromYmd(20260914);
  ReadingCalendar::DigitBuffer buf;
  ReadingCalendar::beginField(buf, ReadingCalendar::DateField::Month);
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 2));
  const auto once = ReadingCalendar::commitBuffer(d, ReadingCalendar::DateField::Month, buf, 20260101u);
  const auto twice = ReadingCalendar::commitBuffer(once, ReadingCalendar::DateField::Month, buf, 20260101u);
  EXPECT_EQ(ReadingCalendar::packYmd(once), ReadingCalendar::packYmd(twice));
  EXPECT_EQ(ReadingCalendar::packYmd(twice), 20260214u);
}

TEST(ReadingCalendar, NextFieldStopsOnDay) {
  EXPECT_EQ(ReadingCalendar::nextField(ReadingCalendar::DateField::Year), ReadingCalendar::DateField::Month);
  EXPECT_EQ(ReadingCalendar::nextField(ReadingCalendar::DateField::Month), ReadingCalendar::DateField::Day);
  EXPECT_EQ(ReadingCalendar::nextField(ReadingCalendar::DateField::Day), ReadingCalendar::DateField::Day);
}

TEST(ReadingCalendar, BarFillZeroNeed) {
  EXPECT_EQ(ReadingCalendar::barFillPermille(0, 0), 0);
  EXPECT_EQ(ReadingCalendar::barFillPermille(5, 0), 0);
}

TEST(ReadingCalendar, BarFillCapsAtMax) {
  EXPECT_EQ(ReadingCalendar::barFillPermille(10, 10), ReadingCalendar::kBarFillMax);
  EXPECT_EQ(ReadingCalendar::barFillPermille(12, 10), ReadingCalendar::kBarFillMax);
}

TEST(ReadingCalendar, BarFillRoundsNearest) { EXPECT_EQ(ReadingCalendar::barFillPermille(1, 3), 333); }

TEST(ReadingCalendar, DigitYearFourThenCommit) {
  ReadingCalendar::CivilDate d = ReadingCalendar::civilFromYmd(20260914);
  ReadingCalendar::DigitBuffer buf;
  ReadingCalendar::beginField(buf, ReadingCalendar::DateField::Year);
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 2));
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 0));
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 2));
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 7));
  EXPECT_FALSE(ReadingCalendar::pushDigit(buf, 0));
  d = ReadingCalendar::commitBuffer(d, ReadingCalendar::DateField::Year, buf, 20260101u);
  EXPECT_EQ(ReadingCalendar::packYmd(d), 20270914u);
}

TEST(ReadingCalendar, FormatFieldShowsTypedDigits) {
  const ReadingCalendar::CivilDate d = ReadingCalendar::civilFromYmd(20260914);
  ReadingCalendar::DigitBuffer buf;
  ReadingCalendar::beginField(buf, ReadingCalendar::DateField::Day);
  ASSERT_TRUE(ReadingCalendar::pushDigit(buf, 3));
  char shown[16];
  ReadingCalendar::formatField(shown, sizeof(shown), ReadingCalendar::DateField::Day, d, buf,
                               ReadingCalendar::DateField::Day);
  EXPECT_STREQ(shown, "3");
  ReadingCalendar::formatField(shown, sizeof(shown), ReadingCalendar::DateField::Month, d, buf,
                               ReadingCalendar::DateField::Day);
  EXPECT_STREQ(shown, "09");
}

TEST(ReadingCalendar, PaceShowsBar) {
  ReadingCalendar::DailyPace none;
  EXPECT_FALSE(ReadingCalendar::paceShowsBar(none));
  ReadingCalendar::DailyPace estimateOnly;
  estimateOnly.hasEstimate = true;
  EXPECT_FALSE(ReadingCalendar::paceShowsBar(estimateOnly));
  ReadingCalendar::DailyPace needOnly;
  needOnly.need = 10;
  EXPECT_FALSE(ReadingCalendar::paceShowsBar(needOnly));
  ReadingCalendar::DailyPace both;
  both.hasEstimate = true;
  both.need = 10;
  EXPECT_TRUE(ReadingCalendar::paceShowsBar(both));
}

TEST(ReadingCalendar, PaceNeedsThreeReadingDays) {
  const uint32_t today = ReadingCalendar::packYmd(2026, 10, 12);
  ReadingCalendar::ReadingPace pace;
  ReadingCalendar::addPaceDay(pace, today, 40, today);
  ReadingCalendar::addPaceDay(pace, ReadingCalendar::addDays(today, -1), 40, today);
  EXPECT_FALSE(pace.known());
  EXPECT_EQ(ReadingCalendar::daysToFinish(100, pace), 0);
  ReadingCalendar::addPaceDay(pace, ReadingCalendar::addDays(today, -2), 40, today);
  EXPECT_TRUE(pace.known());
  EXPECT_EQ(pace.pages, 120u);
  EXPECT_EQ(pace.spanDays, 3);
}

TEST(ReadingCalendar, PaceCountsDaysOffInTheWindow) {
  const uint32_t today = ReadingCalendar::packYmd(2026, 10, 12);
  ReadingCalendar::ReadingPace pace;
  // 30 pages on each of three days spread over ten days: 9 pages a day.
  ReadingCalendar::addPaceDay(pace, ReadingCalendar::addDays(today, -9), 30, today);
  ReadingCalendar::addPaceDay(pace, ReadingCalendar::addDays(today, -4), 30, today);
  ReadingCalendar::addPaceDay(pace, today, 30, today);
  EXPECT_EQ(pace.spanDays, 10);
  EXPECT_EQ(ReadingCalendar::daysToFinish(90, pace), 10);
  EXPECT_EQ(ReadingCalendar::daysToFinish(91, pace), 11);
  EXPECT_EQ(ReadingCalendar::daysToFinish(1, pace), 1);
  EXPECT_EQ(ReadingCalendar::daysToFinish(0, pace), 0);
}

TEST(ReadingCalendar, PaceIgnoresOldAndFutureDays) {
  const uint32_t today = ReadingCalendar::packYmd(2026, 10, 12);
  ReadingCalendar::ReadingPace pace;
  ReadingCalendar::addPaceDay(pace, ReadingCalendar::addDays(today, -14), 500, today);
  ReadingCalendar::addPaceDay(pace, ReadingCalendar::addDays(today, 1), 500, today);
  ReadingCalendar::addPaceDay(pace, ReadingCalendar::addDays(today, -3), 0, today);
  EXPECT_EQ(pace.pages, 0u);
  EXPECT_EQ(pace.readingDays, 0);
  EXPECT_EQ(pace.spanDays, 0);
}

TEST(ReadingCalendar, DaysToFinishCaps) {
  const uint32_t today = ReadingCalendar::packYmd(2026, 10, 12);
  ReadingCalendar::ReadingPace pace;
  for (int i = 0; i < 3; ++i) ReadingCalendar::addPaceDay(pace, ReadingCalendar::addDays(today, -13 + i), 1, today);
  EXPECT_EQ(ReadingCalendar::daysToFinish(100000, pace), 999);
}

TEST(ReadingCalendar, ReadingStreak) {
  struct Day {
    uint32_t ymd;
    uint32_t pages;
  };
  const uint32_t today = ReadingCalendar::packYmd(2026, 11, 22);
  const Day broken[] = {{ReadingCalendar::packYmd(2026, 11, 10), 5}};
  EXPECT_EQ(ReadingCalendar::readingStreak(today, broken, 1), 0);

  const Day empty[] = {{today, 0}};
  EXPECT_EQ(ReadingCalendar::readingStreak(today, empty, 1), 0);

  const Day todayOnly[] = {{today, 12}};
  EXPECT_EQ(ReadingCalendar::readingStreak(today, todayOnly, 1), 1);

  const uint32_t yday = ReadingCalendar::addDays(today, -1);
  const uint32_t two = ReadingCalendar::addDays(today, -2);
  const Day openToday[] = {{yday, 4}, {two, 3}};
  EXPECT_EQ(ReadingCalendar::readingStreak(today, openToday, 2), 2);

  Day twelve[12];
  for (int i = 0; i < 12; ++i) {
    twelve[i].ymd = ReadingCalendar::addDays(today, -i);
    twelve[i].pages = 2;
  }
  EXPECT_EQ(ReadingCalendar::readingStreak(today, twelve, 12), 12);
}
