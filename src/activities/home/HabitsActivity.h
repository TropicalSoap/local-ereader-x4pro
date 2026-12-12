#pragma once

#include "GoalRoster.h"
#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "util/ButtonNavigator.h"

class HabitsActivity final : public Activity {
 public:
  explicit HabitsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Habits", renderer, mappedInput) {}
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  ButtonNavigator buttonNavigator;
  OptionPopup optionPopup;
  GoalRoster::Layout roster{};
  int selectedGoal = 0;
  std::string pendingPath;
  std::string pendingTitle;

  void openSetGoalMenu(const char* path, const char* title, bool canClear);
  void applyDaysGoal(uint32_t days);
  void applyDateGoal(uint32_t dueYmd);
  void startPickBook();
};
