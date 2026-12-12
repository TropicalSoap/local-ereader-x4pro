#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace ReadingCalendar {

constexpr uint16_t kMinSaneYear = 2024;
constexpr uint16_t kMaxSaneYear = 2099;
constexpr int kMaxStoredDays = 400;

inline bool yearIsSane(const uint16_t year) { return year >= kMinSaneYear && year <= kMaxSaneYear; }

inline uint8_t daysInMonth(const uint16_t year, const uint8_t month) {
  static const uint8_t kDays[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month == 2) {
    const bool leap = (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
    return leap ? 29 : 28;
  }
  if (month < 1 || month > 12) return 31;
  return kDays[month];
}

inline const char* monthName(const uint8_t month) {
  static const char* kNames[] = {"",     "January", "February",  "March",   "April",    "May",     "June",
                                 "July", "August",  "September", "October", "November", "December"};
  if (month < 1 || month > 12) return "";
  return kNames[month];
}

inline uint32_t packYmd(const uint16_t year, const uint8_t month, const uint8_t day) {
  return static_cast<uint32_t>(year) * 10000u + static_cast<uint32_t>(month) * 100u + day;
}

inline void unpackYmd(const uint32_t ymd, uint16_t& year, uint8_t& month, uint8_t& day) {
  year = static_cast<uint16_t>(ymd / 10000u);
  month = static_cast<uint8_t>((ymd / 100u) % 100u);
  day = static_cast<uint8_t>(ymd % 100u);
}

// Howard Hinnant civil date. daysFromCivil(1970, 1, 1) == 0.
inline int daysFromCivil(int year, unsigned month, unsigned day) {
  year -= month <= 2;
  const int era = (year >= 0 ? year : year - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(year - era * 400);
  const unsigned doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<int>(doe) - 719468;
}

inline void civilFromDays(int z, int& year, unsigned& month, unsigned& day) {
  z += 719468;
  const int era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = static_cast<unsigned>(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  year = static_cast<int>(yoe) + era * 400;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  day = doy - (153 * mp + 2) / 5 + 1;
  month = mp < 10 ? mp + 3 : mp - 9;
  year += (month <= 2);
}

inline int daysBetween(const uint32_t fromYmd, const uint32_t toYmd) {
  uint16_t y0, y1;
  uint8_t m0, d0, m1, d1;
  unpackYmd(fromYmd, y0, m0, d0);
  unpackYmd(toYmd, y1, m1, d1);
  return daysFromCivil(y1, m1, d1) - daysFromCivil(y0, m0, d0);
}

inline uint32_t addDays(const uint32_t ymd, const int deltaDays) {
  uint16_t y;
  uint8_t m, d;
  unpackYmd(ymd, y, m, d);
  int year = 0;
  unsigned month = 0;
  unsigned day = 0;
  civilFromDays(daysFromCivil(y, m, d) + deltaDays, year, month, day);
  return packYmd(static_cast<uint16_t>(year), static_cast<uint8_t>(month), static_cast<uint8_t>(day));
}

// Sunday = 0. Unix epoch 1970-01-01 is Thursday.
inline uint8_t weekdaySunday0(const uint32_t ymd) {
  uint16_t y;
  uint8_t m, d;
  unpackYmd(ymd, y, m, d);
  const int z = daysFromCivil(y, m, d);
  int w = (z + 4) % 7;
  if (w < 0) w += 7;
  return static_cast<uint8_t>(w);
}

inline bool applyOffsetMinutes(const uint16_t year, const uint8_t month, const uint8_t day, const uint8_t hour,
                               const uint8_t minute, const int offsetMinutes, uint32_t& outYmd) {
  if (month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 || minute > 59) return false;
  int total = static_cast<int>(hour) * 60 + static_cast<int>(minute) + offsetMinutes;
  int dayDelta = 0;
  while (total < 0) {
    total += 1440;
    dayDelta--;
  }
  while (total >= 1440) {
    total -= 1440;
    dayDelta++;
  }
  uint32_t ymd = packYmd(year, month, day);
  if (dayDelta != 0) ymd = addDays(ymd, dayDelta);
  uint16_t y;
  uint8_t mo, da;
  unpackYmd(ymd, y, mo, da);
  if (!yearIsSane(y)) return false;
  outYmd = ymd;
  return true;
}

inline uint8_t intensity(const uint32_t pages) {
  if (pages == 0) return 0;
  if (pages <= 4) return 1;
  if (pages <= 14) return 2;
  if (pages <= 29) return 3;
  return 4;
}

inline uint32_t pagesPerDay(const uint32_t pagesLeft, int daysLeft) {
  if (daysLeft < 1) daysLeft = 1;
  return (pagesLeft + static_cast<uint32_t>(daysLeft) - 1u) / static_cast<uint32_t>(daysLeft);
}

// The reader's own pace: pages read in the last kPaceWindowDays, spread over
// the days from the first reading day in that window through today, so days
// off count. Fewer than kPaceMinReadingDays reading days is not enough history.
constexpr int kPaceWindowDays = 14;
constexpr int kPaceMinReadingDays = 3;

struct ReadingPace {
  uint32_t pages = 0;
  int spanDays = 0;
  int readingDays = 0;
  bool known() const { return readingDays >= kPaceMinReadingDays && pages > 0 && spanDays > 0; }
};

inline void addPaceDay(ReadingPace& pace, const uint32_t dayYmd, const uint32_t pages, const uint32_t todayYmd) {
  if (pages == 0) return;
  const int age = daysBetween(dayYmd, todayYmd);
  if (age < 0 || age >= kPaceWindowDays) return;
  pace.pages += pages;
  pace.readingDays++;
  if (age + 1 > pace.spanDays) pace.spanDays = age + 1;
}

// Days to read pagesLeft at that pace, rounded up, capped at 999. 0 when the
// pace is not known or nothing is left.
inline int daysToFinish(const uint32_t pagesLeft, const ReadingPace& pace) {
  if (!pace.known() || pagesLeft == 0) return 0;
  const uint64_t days =
      (static_cast<uint64_t>(pagesLeft) * static_cast<uint64_t>(pace.spanDays) + pace.pages - 1u) / pace.pages;
  return days > 999u ? 999 : static_cast<int>(days);
}

enum class TurnDir : uint8_t { Back, Forward };

inline uint32_t applyTurn(const uint32_t turnsDone, const TurnDir dir) {
  if (dir == TurnDir::Forward) return turnsDone < 0xFFFFFFFFu ? turnsDone + 1u : turnsDone;
  return turnsDone > 0 ? turnsDone - 1u : 0;
}

struct DailyPace {
  uint32_t need = 0;
  uint32_t done = 0;
  uint32_t remaining = 0;
  bool hasEstimate = false;
};

struct GoalDaySnap {
  uint32_t pagesLeftAtDayStart = 0;
  uint32_t needAtDayStart = 0;
  uint32_t dayStartYmd = 0;
  uint32_t turnsDone = 0;
};

inline DailyPace dailyPace(const bool hasEstimate, const uint32_t lastPagesLeft, const uint32_t needAtDayStart,
                           const uint32_t turnsDone, const uint32_t dayStartYmd, const uint32_t todayYmd,
                           const int daysUntilDue) {
  DailyPace pace;
  if (dayStartYmd != todayYmd) {
    if (!hasEstimate) return pace;
    pace.need = pagesPerDay(lastPagesLeft, daysUntilDue < 1 ? 1 : daysUntilDue);
    pace.done = 0;
    pace.remaining = pace.need;
    pace.hasEstimate = true;
    return pace;
  }
  pace.need = needAtDayStart;
  pace.done = turnsDone;
  pace.remaining = pace.need > pace.done ? pace.need - pace.done : 0;
  pace.hasEstimate = pace.need > 0 || hasEstimate;
  return pace;
}

inline GoalDaySnap snapGoalDay(const GoalDaySnap& prev, const uint32_t freezePagesLeft, const uint32_t todayYmd,
                               const int daysUntilDue) {
  if (prev.dayStartYmd == todayYmd) return prev;
  GoalDaySnap next;
  next.pagesLeftAtDayStart = freezePagesLeft;
  next.needAtDayStart = pagesPerDay(freezePagesLeft, daysUntilDue < 1 ? 1 : daysUntilDue);
  next.dayStartYmd = todayYmd;
  next.turnsDone = 0;
  return next;
}

enum class DateField : uint8_t { Year, Month, Day };

inline void clampCivilDate(uint16_t& year, uint8_t& month, uint8_t& day) {
  if (year < kMinSaneYear) year = kMinSaneYear;
  if (year > kMaxSaneYear) year = kMaxSaneYear;
  if (month < 1) month = 1;
  if (month > 12) month = 12;
  const uint8_t maxDay = daysInMonth(year, month);
  if (day < 1) day = 1;
  if (day > maxDay) day = maxDay;
}

inline void stepDateField(uint16_t& year, uint8_t& month, uint8_t& day, const DateField field, const int delta) {
  if (delta == 0) return;
  switch (field) {
    case DateField::Year: {
      const int next = static_cast<int>(year) + delta;
      if (next < static_cast<int>(kMinSaneYear)) {
        year = kMinSaneYear;
      } else if (next > static_cast<int>(kMaxSaneYear)) {
        year = kMaxSaneYear;
      } else {
        year = static_cast<uint16_t>(next);
      }
      clampCivilDate(year, month, day);
      break;
    }
    case DateField::Month: {
      int next = static_cast<int>(month) + delta;
      while (next < 1) next += 12;
      while (next > 12) next -= 12;
      month = static_cast<uint8_t>(next);
      clampCivilDate(year, month, day);
      break;
    }
    case DateField::Day: {
      const uint8_t maxDay = daysInMonth(year, month);
      int next = static_cast<int>(day) + delta;
      while (next < 1) next += maxDay;
      while (next > maxDay) next -= maxDay;
      day = static_cast<uint8_t>(next);
      break;
    }
  }
}

inline bool ymdIsSane(const uint32_t ymd) {
  uint16_t year = 0;
  uint8_t month = 0, day = 0;
  unpackYmd(ymd, year, month, day);
  if (!yearIsSane(year)) return false;
  if (month < 1 || month > 12) return false;
  if (day < 1 || day > daysInMonth(year, month)) return false;
  return true;
}

struct CivilDate {
  uint16_t year = kMinSaneYear;
  uint8_t month = 1;
  uint8_t day = 1;
};

struct DigitBuffer {
  uint8_t filled = 0;
  uint8_t capacity = 0;
  uint8_t digits[4] = {};
};

inline uint8_t digitCapacity(const DateField field) { return field == DateField::Year ? 4 : 2; }

inline uint32_t packYmd(const CivilDate& d) { return packYmd(d.year, d.month, d.day); }

inline void clampCivilDate(CivilDate& d) { clampCivilDate(d.year, d.month, d.day); }

inline CivilDate civilFromYmd(const uint32_t ymd) {
  CivilDate d;
  unpackYmd(ymd, d.year, d.month, d.day);
  clampCivilDate(d);
  return d;
}

inline CivilDate floorMinYmd(CivilDate d, const uint32_t minYmd) {
  if (minYmd != 0 && packYmd(d) < minYmd) unpackYmd(minYmd, d.year, d.month, d.day);
  return d;
}

inline void beginField(DigitBuffer& buf, const DateField field) {
  buf.filled = 0;
  buf.capacity = digitCapacity(field);
  buf.digits[0] = 0;
  buf.digits[1] = 0;
  buf.digits[2] = 0;
  buf.digits[3] = 0;
}

inline bool pushDigit(DigitBuffer& buf, const uint8_t digit) {
  if (digit > 9 || buf.filled >= buf.capacity) return false;
  buf.digits[buf.filled++] = digit;
  return true;
}

inline void popDigit(DigitBuffer& buf) {
  if (buf.filled == 0) return;
  buf.filled--;
}

inline bool parseDigits(const DigitBuffer& buf, uint16_t& out) {
  if (buf.filled == 0) return false;
  uint32_t v = 0;
  for (uint8_t i = 0; i < buf.filled; ++i) v = v * 10u + buf.digits[i];
  if (v > 65535u) v = 65535u;
  out = static_cast<uint16_t>(v);
  return true;
}

inline CivilDate applyParsed(CivilDate committed, const DateField field, const uint16_t parsed, const uint32_t minYmd) {
  switch (field) {
    case DateField::Year:
      committed.year = parsed;
      break;
    case DateField::Month:
      committed.month = parsed > 255 ? 255 : static_cast<uint8_t>(parsed);
      break;
    case DateField::Day:
      committed.day = parsed > 255 ? 255 : static_cast<uint8_t>(parsed);
      break;
  }
  clampCivilDate(committed);
  return floorMinYmd(committed, minYmd);
}

inline CivilDate commitBuffer(CivilDate committed, const DateField field, const DigitBuffer& buf,
                              const uint32_t minYmd) {
  clampCivilDate(committed);
  uint16_t parsed = 0;
  if (!parseDigits(buf, parsed)) return floorMinYmd(committed, minYmd);
  return applyParsed(committed, field, parsed, minYmd);
}

inline DateField nextField(const DateField field) {
  if (field == DateField::Year) return DateField::Month;
  if (field == DateField::Month) return DateField::Day;
  return DateField::Day;
}

inline void formatField(char* out, const size_t n, const DateField field, const CivilDate& committed,
                        const DigitBuffer& typing, const DateField active) {
  if (!out || n == 0) return;
  if (typing.filled > 0 && field == active) {
    size_t i = 0;
    for (; i < typing.filled && i + 1 < n; ++i) out[i] = static_cast<char>('0' + typing.digits[i]);
    out[i] = 0;
    return;
  }
  if (field == DateField::Year) {
    snprintf(out, n, "%04u", committed.year);
  } else if (field == DateField::Month) {
    snprintf(out, n, "%02u", committed.month);
  } else {
    snprintf(out, n, "%02u", committed.day);
  }
}

constexpr uint16_t kBarFillMax = 1000;

inline uint16_t barFillPermille(const uint32_t done, const uint32_t need) {
  if (need == 0) return 0;
  if (done >= need) return kBarFillMax;
  return static_cast<uint16_t>((static_cast<uint64_t>(done) * kBarFillMax + need / 2u) / need);
}

inline bool paceShowsBar(const DailyPace& p) { return p.hasEstimate && p.need > 0; }

struct MonthSpan {
  uint32_t monthFirst = 0;
  uint32_t monthLast = 0;
  uint32_t firstSunday = 0;
  int weeks = 5;
};

inline MonthSpan monthSpan(const uint32_t todayYmd) {
  uint16_t year = 0;
  uint8_t month = 0, day = 0;
  unpackYmd(todayYmd, year, month, day);
  MonthSpan span;
  span.monthFirst = packYmd(year, month, 1);
  span.monthLast = packYmd(year, month, daysInMonth(year, month));
  span.firstSunday = addDays(span.monthFirst, -static_cast<int>(weekdaySunday0(span.monthFirst)));
  const int spanDays = daysBetween(span.firstSunday, span.monthLast) + 1;
  int weeks = (spanDays + 6) / 7;
  if (weeks < 4) weeks = 4;
  if (weeks > 6) weeks = 6;
  span.weeks = weeks;
  return span;
}

// Consecutive days with pages > 0, ending today, or yesterday if today has
// not been logged yet. 0 when the date is unknown or the run is broken.
template <typename Day>
inline int readingStreak(const uint32_t todayYmd, const Day* days, const int n) {
  if (!ymdIsSane(todayYmd) || days == nullptr || n <= 0) return 0;
  auto pagesOn = [days, n](const uint32_t ymd) -> uint32_t {
    for (int i = 0; i < n; ++i) {
      if (days[i].ymd == ymd) return days[i].pages;
    }
    return 0;
  };
  uint32_t end = todayYmd;
  if (pagesOn(end) == 0) {
    end = addDays(todayYmd, -1);
    if (!ymdIsSane(end) || pagesOn(end) == 0) return 0;
  }
  int streak = 0;
  uint32_t day = end;
  while (ymdIsSane(day) && pagesOn(day) > 0) {
    ++streak;
    if (streak >= kMaxStoredDays) break;
    day = addDays(day, -1);
  }
  return streak;
}

}  // namespace ReadingCalendar
