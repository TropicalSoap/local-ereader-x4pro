#pragma once

#include <cstdint>

struct ReadingGoal;

namespace GoalCopy {

struct Presentation {
  const char* title = "";
  char dueLine[40] = {};
  char paceLine[48] = {};
  uint32_t donePages = 0;
  uint32_t needPages = 0;
  uint32_t remainingPages = 0;
  bool hasPace = false;
};

struct HomePace {
  enum Kind { Hidden, TitleAndToday, GoalOnly } kind = Hidden;
  const char* title = "";
  char suffix[40] = "";
};

Presentation present(const ReadingGoal& goal, uint32_t todayYmd);
HomePace homePace(const ReadingGoal& goal, uint32_t todayYmd);
const char* monthAbbr(uint8_t month);

}  // namespace GoalCopy
