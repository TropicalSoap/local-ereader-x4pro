#include "OrbitListChrome.h"

#include <HalPowerManager.h>
#include <LayoutProbe.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "fontIds.h"

namespace {

constexpr int kBatteryW = 22;
constexpr int kBatteryH = 11;

void drawBattery(GfxRenderer& renderer, const int x, const int y) {
  LAYOUT_PROBE_BATTERY(x, y, kBatteryW + 2, kBatteryH);
  const int pct = powerManager.getBatteryPercentage();
  renderer.drawRect(x, y, kBatteryW, kBatteryH, true);
  renderer.fillRect(x + kBatteryW, y + 3, 2, 5, true);
  const int fill = pct <= 0 ? 0 : (pct * 18) / 100;
  if (fill > 0) renderer.fillRect(x + 2, y + 2, fill, 7, true);
}

}  // namespace

void OrbitListChrome::draw(GfxRenderer& renderer, const Rect headerRect, const char* backLabel, const char* kicker,
                           const char* title, const char* rightLabel) {
  (void)kicker;
  (void)backLabel;
  const int bandTop = headerRect.y;
  const int bandH = headerRect.height > 0 ? headerRect.height : 56;
  const char* name = (title && title[0]) ? title : "";
  char heading[96];
  snprintf(heading, sizeof(heading), "< %s", name);

  char batLabel[8];
  const int pct = powerManager.getBatteryPercentage();
  snprintf(batLabel, sizeof(batLabel), "%d%%", pct);
  const int batLabelW = renderer.getTextWidth(UI_10_FONT_ID, batLabel);
  const int batX = headerRect.x + headerRect.width - 28;
  const int textY = bandTop + std::max(0, (bandH - renderer.getLineHeight(UI_12_FONT_ID)) / 2);
  const int maxW = batX - 8 - batLabelW - 16 - (headerRect.x + 16);
  const auto shown = maxW > 16 ? renderer.truncatedText(UI_12_FONT_ID, heading, maxW) : std::string(heading);
  renderer.drawText(UI_12_FONT_ID, headerRect.x + 16, textY, shown.c_str(), true);
  drawBattery(renderer, batX, bandTop + std::max(0, (bandH - kBatteryH) / 2));
  renderer.drawText(UI_10_FONT_ID, batX - 8 - batLabelW,
                    bandTop + std::max(0, (bandH - renderer.getLineHeight(UI_10_FONT_ID)) / 2), batLabel, true);
  (void)rightLabel;
  renderer.drawLine(headerRect.x, bandTop + bandH - 1, headerRect.x + headerRect.width - 1, bandTop + bandH - 1, true);
}
