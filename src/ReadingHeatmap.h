#pragma once

#include <cstdint>

class GfxRenderer;
struct Rect;

namespace ReadingHeatmap {

struct GridLayout {
  int cell = 8;
  int colStep = 10;
  int rowStep = 10;
  int weeks = 5;
  int width = 0;
  int height = 0;
};

constexpr int kHabitsMonthMaxH = 222;

bool localToday(uint32_t& ymd);
GridLayout monthLayout(int innerW, int maxH, uint32_t todayYmd);
void drawMonthGrid(GfxRenderer& renderer, Rect rect, uint32_t todayYmd, bool ink = true);

}  // namespace ReadingHeatmap
