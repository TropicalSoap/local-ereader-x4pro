#pragma once

#include <GfxRenderer.h>

#include "CrossPointSettings.h"
#include "components/themes/BaseTheme.h"

// Portfolio list chrome for Orbit: back label, sans kicker, serif title,
// battery, and 1px ink rules at the list row pitch. Other themes keep
// GUI.drawHeader / GUI.drawButtonHints.
namespace OrbitListChrome {

inline bool active() { return SETTINGS.uiTheme == CrossPointSettings::UI_THEME::ORBIT; }

void draw(GfxRenderer& renderer, Rect headerRect, const char* backLabel, const char* kicker, const char* title,
          const char* rightLabel = nullptr);

}  // namespace OrbitListChrome
