#include "GoalCopy.h"

#include <I18n.h>
#include <ReadingCalendar.h>

#include <cstdio>

#include "ReadingLog.h"

namespace GoalCopy {
namespace {

constexpr StrId kMonthAbbr[13] = {
    StrId::STR_NONE_OPT,  StrId::STR_MONTH_JAN, StrId::STR_MONTH_FEB, StrId::STR_MONTH_MAR, StrId::STR_MONTH_APR,
    StrId::STR_MONTH_MAY, StrId::STR_MONTH_JUN, StrId::STR_MONTH_JUL, StrId::STR_MONTH_AUG, StrId::STR_MONTH_SEP,
    StrId::STR_MONTH_OCT, StrId::STR_MONTH_NOV, StrId::STR_MONTH_DEC};

const char* bookLabel(const ReadingGoal& goal) {
  return goal.bookTitle.empty() ? goal.bookPath.c_str() : goal.bookTitle.c_str();
}

}  // namespace

const char* monthAbbr(const uint8_t month) {
  if (month < 1 || month > 12) return "";
  return I18N.get(kMonthAbbr[month]);
}

Presentation present(const ReadingGoal& goal, const uint32_t todayYmd) {
  Presentation view{};
  view.title = bookLabel(goal);

  uint16_t dueYear = 0, todayYear = 0;
  uint8_t dueMonth = 0, dueDay = 0, ignoreMonth = 0, ignoreDay = 0;
  ReadingCalendar::unpackYmd(goal.dueYmd, dueYear, dueMonth, dueDay);
  ReadingCalendar::unpackYmd(todayYmd, todayYear, ignoreMonth, ignoreDay);
  const char* month = monthAbbr(dueMonth);
  if (dueYear != todayYear) {
    snprintf(view.dueLine, sizeof(view.dueLine), tr(STR_GOAL_FINISH_BY_YEAR), month, static_cast<unsigned>(dueDay),
             static_cast<unsigned>(dueYear));
  } else {
    snprintf(view.dueLine, sizeof(view.dueLine), tr(STR_GOAL_FINISH_BY), month, static_cast<unsigned>(dueDay));
  }

  if (todayYmd == 0) {
    snprintf(view.paceLine, sizeof(view.paceLine), "%s", tr(STR_HABITS_SYNC_CLOCK));
    return view;
  }

  const auto pace = READING_LOG.paceOf(goal, todayYmd);
  view.donePages = pace.done;
  view.needPages = pace.need;
  view.remainingPages = pace.remaining;
  view.hasPace = pace.hasEstimate && pace.need > 0;
  if (!view.hasPace) {
    snprintf(view.paceLine, sizeof(view.paceLine), "%s", tr(STR_GOAL_OPEN_BOOK));
  } else if (pace.remaining == 0) {
    snprintf(view.paceLine, sizeof(view.paceLine), "%s", tr(STR_GOAL_TODAY_DONE));
  } else {
    snprintf(view.paceLine, sizeof(view.paceLine),
             pace.remaining == 1 ? tr(STR_GOAL_PAGE_LEFT) : tr(STR_GOAL_PAGES_LEFT),
             static_cast<unsigned>(pace.remaining));
  }
  return view;
}

HomePace homePace(const ReadingGoal& goal, const uint32_t todayYmd) {
  HomePace pace;
  const auto daily = READING_LOG.paceOf(goal, todayYmd);
  if (!daily.hasEstimate || daily.need == 0) return pace;
  pace.title = bookLabel(goal);
  pace.kind = daily.done > 0 ? HomePace::TitleAndToday : HomePace::GoalOnly;
  if (daily.remaining == 0) {
    snprintf(pace.suffix, sizeof(pace.suffix), "%s", tr(STR_GOAL_TODAY_DONE));
  } else {
    snprintf(pace.suffix, sizeof(pace.suffix), daily.remaining == 1 ? tr(STR_GOAL_PAGE_LEFT) : tr(STR_GOAL_PAGES_LEFT),
             static_cast<unsigned>(daily.remaining));
  }
  return pace;
}

}  // namespace GoalCopy
