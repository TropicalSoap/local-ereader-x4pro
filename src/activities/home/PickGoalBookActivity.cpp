#include "PickGoalBookActivity.h"

#include <I18n.h>

#include "GoalCopy.h"
#include "ReadingHeatmap.h"
#include "ReadingLog.h"
#include "RecentBooksStore.h"
#include "components/AureliusHud.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

static_assert(GoalBookPick::kMaxStoredGoals == ReadingLog::kMaxGoals);

PickGoalBookActivity::PickGoalBookActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("PickGoalBook", renderer, mappedInput) {}

int PickGoalBookActivity::listCount() const { return entryCount; }

const char* PickGoalBookActivity::headerTitle() const { return tr(STR_GOAL_PICK_BOOK); }

void PickGoalBookActivity::onEnter() {
  UiListActivity::onEnter();
  loadEntries();
}

void PickGoalBookActivity::onBackButton() {
  ActivityResult res;
  res.isCancelled = true;
  setResult(std::move(res));
  finish();
}

bool PickGoalBookActivity::handleButtons() {
  if (entryCount == 0 && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    onBackButton();
    return true;
  }
  return UiListActivity::handleButtons();
}

void PickGoalBookActivity::loadEntries() {
  const auto& books = RECENT_BOOKS.getBooks();
  const auto& goals = READING_LOG.getGoals();
  int n = 0;
  {
    // PathTitle buffers must die before present(); both together exceed 256-byte locals.
    GoalBookPick::PathTitle recentBuf[GoalBookPick::kMaxRecents];
    GoalBookPick::PathTitle goalBuf[GoalBookPick::kMaxStoredGoals];
    int nR = 0;
    for (const auto& book : books) {
      if (nR >= GoalBookPick::kMaxRecents) break;
      if (RecentBooksStore::isMissing(book)) continue;
      recentBuf[nR++] = {book.path.c_str(), book.title.c_str()};
    }
    int nG = static_cast<int>(goals.size());
    if (nG > GoalBookPick::kMaxStoredGoals) nG = GoalBookPick::kMaxStoredGoals;
    for (int i = 0; i < nG; ++i) {
      goalBuf[i] = {goals[static_cast<size_t>(i)].bookPath.c_str(), goals[static_cast<size_t>(i)].bookTitle.c_str()};
    }
    n = GoalBookPick::collect(collected, kCap, recentBuf, nR, goalBuf, nG);
  }
  uint32_t today = 0;
  ReadingHeatmap::localToday(today);

  entryCount = 0;
  for (int i = 0; i < n && entryCount < kCap; ++i) {
    Entry& e = entries[entryCount];
    e.path = collected[i].path ? collected[i].path : "";
    e.title = collected[i].title && collected[i].title[0] ? collected[i].title : e.path;
    e.hasGoal = collected[i].hasGoal;
    e.subtitle.clear();
    if (e.hasGoal) {
      if (const ReadingGoal* g = READING_LOG.goalFor(e.path.c_str())) {
        const auto view = GoalCopy::present(*g, today);
        e.subtitle = view.hasPace ? view.paceLine : view.dueLine;
      }
    }
    ++entryCount;
  }
  rebuildRowItems();
}

void PickGoalBookActivity::rebuildRowItems() {
  for (int i = 0; i < entryCount; ++i) {
    fui::ListItem item;
    item.label = entries[i].title.c_str();
    if (!entries[i].subtitle.empty()) item.subtitle = entries[i].subtitle.c_str();
    item.actionValue = static_cast<int16_t>(i);
    rowItems[i] = item;
  }
}

void PickGoalBookActivity::activateIndex(const int index) {
  if (index < 0 || index >= entryCount) return;
  app.clearTapFlash();
  const auto& e = entries[static_cast<size_t>(index)];
  ActivityResult res{BookPickResult{e.path, e.title}};
  res.isCancelled = false;
  setResult(std::move(res));
  finish();
}

void PickGoalBookActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(AureliusHud::contentTop(metrics.topPadding + metrics.headerHeight)), 0,
                  static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  if (entryCount <= 0) {
    screen.centeredText(tr(STR_GOAL_NO_BOOKS), screen.theme().bodyText);
    return;
  }

  fui::ListProps props;
  props.items = rowItems;
  props.count = static_cast<uint16_t>(entryCount);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props, /*hasSubtitle=*/true);
  screen.list(props);
}
