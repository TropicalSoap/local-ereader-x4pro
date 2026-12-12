#include "HabitsActivity.h"

#include <I18n.h>
#include <ReadingCalendar.h>

#include <string>
#include <vector>

#include "AureliusShelf.h"
#include "GoalCopy.h"
#include "GoalDateActivity.h"
#include "PickGoalBookActivity.h"
#include "ReadingHeatmap.h"
#include "ReadingLog.h"
#include "activities/util/IntervalSelectionActivity.h"
#include "components/AureliusHud.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/ButtonNavigator.h"

void HabitsActivity::onEnter() {
  Activity::onEnter();
  selectedGoal = 0;
  requestUpdate();
}

void HabitsActivity::applyDaysGoal(const uint32_t days) {
  uint32_t today = 0;
  if (!ReadingHeatmap::localToday(today)) return;
  if (pendingPath.empty()) return;
  const uint32_t n = days < 1 ? 1 : days;
  const uint32_t due = ReadingCalendar::addDays(today, static_cast<int>(n));
  if (READING_LOG.hasGoal(pendingPath.c_str())) {
    READING_LOG.setDue(pendingPath.c_str(), due);
  } else {
    READING_LOG.setGoal(pendingPath.c_str(), pendingTitle.c_str(), due, today, 0.0f);
  }
}

void HabitsActivity::applyDateGoal(const uint32_t dueYmd) {
  uint32_t today = 0;
  if (!ReadingHeatmap::localToday(today)) return;
  if (pendingPath.empty()) return;
  const uint32_t due = dueYmd < today ? today : dueYmd;
  if (!ReadingCalendar::ymdIsSane(due)) return;
  if (READING_LOG.hasGoal(pendingPath.c_str())) {
    READING_LOG.setDue(pendingPath.c_str(), due);
  } else {
    READING_LOG.setGoal(pendingPath.c_str(), pendingTitle.c_str(), due, today, 0.0f);
  }
}

void HabitsActivity::openSetGoalMenu(const char* path, const char* title, const bool canClear) {
  if (!path || !path[0]) return;
  pendingPath = path;
  pendingTitle = title ? title : "";
  std::vector<std::string> options;
  options.emplace_back(tr(STR_GOAL_IN_DAYS));
  options.emplace_back(tr(STR_GOAL_BY_DATE));
  if (canClear) options.emplace_back(tr(STR_CLEAR_GOAL));
  optionPopup.show(StrId::STR_SET_GOAL, options, 0, [this](int idx) {
    if (idx == 2) {
      READING_LOG.clearGoal(pendingPath.c_str());
      requestUpdate();
      return;
    }
    uint32_t today = 0;
    if (!ReadingHeatmap::localToday(today)) {
      requestUpdate();
      return;
    }
    if (idx == 0) {
      startActivityForResult(
          std::make_unique<IntervalSelectionActivity>(renderer, mappedInput, "GoalDays", StrId::STR_GOAL_IN_DAYS, 10, 1,
                                                      90, 1, 7, StrId::STR_GOAL_DAYS_FORMAT, false),
          [this](const ActivityResult& result) {
            if (!result.isCancelled) applyDaysGoal(std::get<IntervalResult>(result.data).value);
            requestUpdate();
          });
      return;
    }
    uint32_t initial = ReadingCalendar::addDays(today, 10);
    if (const ReadingGoal* existing = READING_LOG.goalFor(pendingPath.c_str())) {
      if (ReadingCalendar::ymdIsSane(existing->dueYmd)) initial = existing->dueYmd;
    }
    startActivityForResult(std::make_unique<GoalDateActivity>(renderer, mappedInput, initial),
                           [this](const ActivityResult& result) {
                             if (!result.isCancelled) applyDateGoal(std::get<IntervalResult>(result.data).value);
                             requestUpdate();
                           });
  });
  requestUpdate();
}

void HabitsActivity::startPickBook() {
  startActivityForResult(
      std::make_unique<PickGoalBookActivity>(renderer, mappedInput), [this](const ActivityResult& result) {
        if (result.isCancelled) return;
        const auto& pick = std::get<BookPickResult>(result.data);
        if (pick.path.empty()) return;
        openSetGoalMenu(pick.path.c_str(), pick.title.c_str(), READING_LOG.hasGoal(pick.path.c_str()));
      });
}

void HabitsActivity::loop() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) || mappedInput.wasHomeGesture()) {
    onGoHome(HomeMenuItem::HABITS);
    return;
  }

  const auto& goals = READING_LOG.getGoals();
  const int goalCount = static_cast<int>(goals.size());
  const int navCount = goalCount + 1;
  buttonNavigator.onNext([this, navCount] {
    selectedGoal = ButtonNavigator::nextIndex(selectedGoal, navCount);
    requestUpdate();
  });
  buttonNavigator.onPrevious([this, navCount] {
    selectedGoal = ButtonNavigator::previousIndex(selectedGoal, navCount);
    requestUpdate();
  });

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (goalCount > 0 && selectedGoal >= 0 && selectedGoal < goalCount) {
      const auto& g = goals[static_cast<size_t>(selectedGoal)];
      openSetGoalMenu(g.bookPath.c_str(), g.bookTitle.c_str(), true);
    } else {
      startPickBook();
    }
    return;
  }

  const int row = GoalRoster::hitRow(roster, mappedInput);
  if (row >= 0) {
    const int idx = roster.windowStart + row;
    if (idx >= 0 && idx < goalCount) {
      selectedGoal = idx;
      const auto& g = goals[static_cast<size_t>(selectedGoal)];
      openSetGoalMenu(g.bookPath.c_str(), g.bookTitle.c_str(), true);
      return;
    }
  }
  const auto& metrics = UITheme::getInstance().getMetrics();
  if (GoalRoster::hitAddGoal(roster, mappedInput, metrics, renderer.getScreenWidth())) startPickBook();
}

void HabitsActivity::render(RenderLock&&) {
  if (AureliusHud::active())
    renderer.clearScreen(AureliusHud::clearByte());
  else
    renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();
  const int x = metrics.contentSidePadding;
  const int w = pageW - 2 * x;

  AureliusShelf::drawPageHead(renderer, tr(STR_GOALS));

  uint32_t today = 0;
  const bool hasDate = ReadingHeatmap::localToday(today);
  const auto& goals = READING_LOG.getGoals();
  if (selectedGoal > static_cast<int>(goals.size())) selectedGoal = static_cast<int>(goals.size());
  const int windowSel = selectedGoal < static_cast<int>(goals.size()) ? selectedGoal : 0;

  const GoalRoster::Chrome chrome{
      .topPadding = AureliusHud::active() ? AureliusHud::chromeTop(true) + 8 : AureliusShelf::pageHeadH(),
      .headerHeight = 0,
      .verticalSpacing = metrics.verticalSpacing,
      .listWithSubtitleRowHeight = metrics.listWithSubtitleRowHeight,
      .listRowHeight = metrics.listRowHeight,
      .listRowGap = metrics.listRowGap,
      .menuRowHeight = metrics.menuRowHeight,
      .buttonHintsHeight = metrics.buttonHintsHeight,
      .heatmapCap = ReadingHeatmap::kHabitsMonthMaxH,
  };
  roster = GoalRoster::measure(chrome, pageH, static_cast<int>(goals.size()), windowSel);

  if (!hasDate) {
    renderer.drawText(UI_10_FONT_ID, x, roster.heatY, tr(STR_HABITS_SYNC_CLOCK),
                      AureliusHud::active() ? AureliusHud::palette().ink : true);
  } else {
    ReadingHeatmap::drawMonthGrid(renderer, Rect{x, roster.heatY, w, roster.heatMaxH}, today,
                                  AureliusHud::active() ? AureliusHud::palette().ink : true);
  }

  GoalRoster::paint(renderer, metrics, roster, goals, selectedGoal, today);
  GoalRoster::paintAddGoal(renderer, metrics, roster, w, selectedGoal == static_cast<int>(goals.size()));

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_SET_GOAL), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  if (optionPopup.isActive()) optionPopup.render(renderer);
  renderer.displayBuffer();
}
