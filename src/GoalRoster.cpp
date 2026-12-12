#include "GoalRoster.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <climits>
#include <cstdio>

#include "GoalCopy.h"
#include "MappedInputManager.h"
#include "ReadingLog.h"
#include "components/AureliusHud.h"
#include "components/themes/BaseTheme.h"
#include "fontIds.h"

static_assert(GoalRoster::kMaxVisible == ReadingLog::kMaxGoals);

namespace {

void paintRow(GfxRenderer& renderer, const ThemeMetrics& metrics, const Rect rect, const GoalCopy::Presentation& view,
              const bool selected) {
  const int radius = metrics.listRowRadius;
  bool ink = !selected;
  if (AureliusHud::active()) {
    const auto pal = AureliusHud::palette();
    if (selected)
      renderer.fillRect(rect.x, rect.y, rect.width, rect.height, pal.ink);
    else
      renderer.drawRect(rect.x, rect.y, rect.width, rect.height, pal.ink);
    if (selected)
      AureliusHud::drawBracketFrame(renderer, rect.x - 2, rect.y - 2, rect.width + 4, rect.height + 4, pal.ink);
    ink = selected ? pal.paper : pal.ink;
  } else if (selected)
    renderer.fillRoundedRect(rect.x, rect.y, rect.width, rect.height, radius, Color::Black);
  else if (metrics.listRowRadius > 0)
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 1, radius, true);

  const int pad = metrics.listSidePadding;
  const int textW = rect.width - 2 * pad;
  const int titleH = renderer.getLineHeight(UI_12_FONT_ID);
  const int smallH = renderer.getLineHeight(UI_10_FONT_ID);
  const int paceW = renderer.getTextWidth(UI_10_FONT_ID, view.paceLine);
  if (rect.height >= metrics.listWithSubtitleRowHeight) {
    int y = rect.y + (rect.height - (titleH + smallH)) / 2;
    const auto title = renderer.truncatedText(UI_12_FONT_ID, view.title, textW, EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, rect.x + pad, y, title.c_str(), ink, EpdFontFamily::BOLD);
    y += titleH;
    const auto due = renderer.truncatedText(UI_10_FONT_ID, view.dueLine, std::max(8, textW - paceW - 8));
    renderer.drawText(UI_10_FONT_ID, rect.x + pad, y, due.c_str(), ink);
    renderer.drawText(UI_10_FONT_ID, rect.x + pad + textW - paceW, y, view.paceLine, ink);
  } else {
    const int y = rect.y + (rect.height - titleH) / 2;
    const auto title =
        renderer.truncatedText(UI_12_FONT_ID, view.title, std::max(8, textW - paceW - 8), EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, rect.x + pad, y, title.c_str(), ink, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, rect.x + pad + textW - paceW, y + (titleH - smallH) / 2, view.paceLine, ink);
  }
}

}  // namespace

void GoalRoster::paint(GfxRenderer& renderer, const ThemeMetrics& metrics, const Layout& lay,
                       const std::vector<ReadingGoal>& goals, const int selected, const uint32_t todayYmd) {
  const int x = metrics.contentSidePadding;
  const int w = renderer.getScreenWidth() - 2 * x;
  if (goals.empty()) {
    renderer.drawText(UI_10_FONT_ID, x, lay.rosterTopY, tr(STR_GOAL_NONE),
                      AureliusHud::active() ? AureliusHud::palette().ink : true);
    return;
  }
  for (int i = 0; i < lay.visible; ++i) {
    const auto& g = goals[static_cast<size_t>(lay.windowStart + i)];
    const GoalCopy::Presentation view = GoalCopy::present(g, todayYmd);
    paintRow(renderer, metrics, Rect{x, lay.rosterTopY + i * lay.rowStep, w, lay.rowH}, view,
             (lay.windowStart + i) == selected);
  }
  const int count = static_cast<int>(goals.size());
  if (count > lay.visible && lay.visible > 0) {
    char line[32];
    snprintf(line, sizeof(line), tr(STR_GOAL_OF), static_cast<unsigned>(lay.windowStart + lay.visible),
             static_cast<unsigned>(count));
    renderer.drawText(UI_10_FONT_ID, x, lay.rosterTopY + lay.visible * lay.rowStep, line,
                      AureliusHud::active() ? AureliusHud::palette().ink : true);
  }
}

void GoalRoster::paintAddGoal(GfxRenderer& renderer, const ThemeMetrics& metrics, const Layout& lay, const int innerW,
                              const bool selected) {
  const int x = metrics.contentSidePadding;
  const int addH = metrics.menuRowHeight;
  const int titleH = renderer.getLineHeight(UI_12_FONT_ID);
  const bool ink = AureliusHud::active() ? AureliusHud::palette().ink : true;
  const bool paper = AureliusHud::active() ? AureliusHud::palette().paper : false;
  if (selected)
    renderer.fillRect(x, lay.addGoalY, innerW, addH, ink);
  else
    renderer.drawRect(x, lay.addGoalY, innerW, addH, ink);
  renderer.drawText(UI_12_FONT_ID, x + 16, lay.addGoalY + (addH - titleH) / 2, tr(STR_SET_GOAL),
                    selected ? paper : ink);
}

int GoalRoster::hitRow(const Layout& lay, MappedInputManager& input) {
  if (lay.visible <= 0 || lay.rowStep <= 0) return -1;
  int row = -1;
  const int hitH = lay.rowH > 0 ? lay.rowH : lay.rowStep;
  const auto touch = input.rowTouch(row, lay.rosterTopY, lay.rowStep, lay.visible, 0, INT32_MAX, hitH);
  if (touch == MappedInputManager::RowTouch::Tap && row >= 0 && row < lay.visible) return row;
  return -1;
}

bool GoalRoster::hitAddGoal(const Layout& lay, MappedInputManager& input, const ThemeMetrics& metrics,
                            const int pageW) {
  const int x = metrics.contentSidePadding;
  const int w = pageW - 2 * x;
  return input.wasTapInRect(x, lay.addGoalY, w, metrics.menuRowHeight);
}
