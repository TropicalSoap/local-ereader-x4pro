#pragma once

#include <string>

#include "GoalBookPick.h"
#include "activities/UiListActivity.h"

class PickGoalBookActivity final : public UiListActivity {
 public:
  PickGoalBookActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

 private:
  struct Entry {
    std::string path;
    std::string title;
    std::string subtitle;
    bool hasGoal = false;
  };

  static constexpr int kCap = GoalBookPick::kMaxCandidates;
  GoalBookPick::Candidate collected[kCap]{};
  Entry entries[kCap];
  int entryCount = 0;
  freeink::ui::ListItem rowItems[kCap]{};

  int listCount() const override;
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;
  void onEnter() override;
  void onBackButton() override;
  bool handleButtons() override;

  void loadEntries();
  void rebuildRowItems();
};
