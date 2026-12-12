#pragma once

#include <cstdint>
#include <vector>

class GfxRenderer;
class MappedInputManager;
struct ReadingGoal;
struct ThemeMetrics;

namespace GoalRoster {

constexpr int kMaxVisible = 10;

struct Chrome {
  int topPadding = 0;
  int headerHeight = 0;
  int verticalSpacing = 0;
  int listWithSubtitleRowHeight = 0;
  int listRowHeight = 0;
  int listRowGap = 0;
  int menuRowHeight = 0;
  int buttonHintsHeight = 0;
  int heatmapCap = 0;
};

struct Layout {
  int heatY = 0;
  int heatMaxH = 0;
  int rosterTopY = 0;
  int rosterH = 0;
  int rowH = 0;
  int rowStep = 0;
  int visible = 0;
  int windowStart = 0;
  int addGoalY = 0;
};

inline Layout measure(const Chrome& chrome, const int pageH, const int goalCount, const int selected) {
  Layout lay;
  const int twoH = chrome.listWithSubtitleRowHeight;
  const int oneH = chrome.listRowHeight;
  const int gap = chrome.listRowGap;
  const int twoStep = twoH + gap;
  const int oneStep = oneH + gap;
  const int addH = chrome.menuRowHeight;
  const int vs = chrome.verticalSpacing;
  const int belowButton = vs;

  const int heatY = chrome.topPadding + chrome.headerHeight + vs;
  const int bottomChrome = chrome.buttonHintsHeight + belowButton + addH + vs;
  const int innerH = pageH - heatY - bottomChrome - vs;
  int count = goalCount;
  if (count < 0) count = 0;
  if (count > kMaxVisible) count = kMaxVisible;

  const int twoNeed = count * twoStep;
  int heatMax = innerH - twoNeed - vs;
  if (heatMax > chrome.heatmapCap) heatMax = chrome.heatmapCap;
  if (heatMax < 0) heatMax = 0;
  int rosterH = innerH - heatMax - vs;
  if (rosterH < 0) rosterH = 0;

  if (rosterH >= twoNeed) {
    lay.rowH = twoH;
    lay.rowStep = twoStep;
  } else {
    const int oneNeed = count * oneStep;
    heatMax = innerH - oneNeed - vs;
    if (heatMax > chrome.heatmapCap) heatMax = chrome.heatmapCap;
    if (heatMax < 0) heatMax = 0;
    rosterH = innerH - heatMax - vs;
    if (rosterH < 0) rosterH = 0;
    lay.rowH = oneH;
    lay.rowStep = oneStep;
  }

  int maxFit = lay.rowStep > 0 ? rosterH / lay.rowStep : 0;
  if (maxFit < 0) maxFit = 0;
  int visible = count;
  int start = 0;
  if (count > maxFit) {
    visible = maxFit;
    start = selected < count - visible ? selected : count - visible;
    if (start < 0) start = 0;
  }

  lay.heatY = heatY;
  lay.heatMaxH = heatMax;
  lay.rosterTopY = heatY + heatMax + vs;
  lay.rosterH = rosterH;
  lay.visible = visible;
  lay.windowStart = start;
  lay.addGoalY = pageH - chrome.buttonHintsHeight - belowButton - addH;
  return lay;
}

void paint(GfxRenderer& renderer, const ThemeMetrics& metrics, const Layout& lay, const std::vector<ReadingGoal>& goals,
           int selected, uint32_t todayYmd);
void paintAddGoal(GfxRenderer& renderer, const ThemeMetrics& metrics, const Layout& lay, int innerW, bool selected);

int hitRow(const Layout& lay, MappedInputManager& input);
bool hitAddGoal(const Layout& lay, MappedInputManager& input, const ThemeMetrics& metrics, int pageW);

}  // namespace GoalRoster
