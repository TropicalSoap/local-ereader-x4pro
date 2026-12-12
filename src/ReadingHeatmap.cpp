#include "ReadingHeatmap.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <ReadingCalendar.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "ReadingLog.h"
#include "components/themes/BaseTheme.h"

namespace {

int cellStep(const int cell) { return cell + (cell >= 8 ? 2 : 1); }

int pickCellForHeight(const int maxH) {
  if (maxH < 5) return 0;
  for (int cell = 36; cell >= 5; --cell) {
    const int step = cellStep(cell);
    const int height = 7 * step - (step - cell);
    if (height <= maxH) return cell;
  }
  return 0;
}

uint32_t sundayOnOrBefore(const uint32_t ymd) {
  return ReadingCalendar::addDays(ymd, -static_cast<int>(ReadingCalendar::weekdaySunday0(ymd)));
}

void fillIntensity(const GfxRenderer& renderer, const int x, const int y, const int cell, const uint8_t intensity,
                   const bool ink) {
  switch (intensity) {
    case 0:
      renderer.drawRect(x, y, cell, cell, ink);
      return;
    case 1:
      renderer.fillRectDither(x, y, cell, cell, ink ? Color::LightGray : Color::DarkGray);
      renderer.drawRect(x, y, cell, cell, ink);
      return;
    case 2:
      renderer.fillRectDither(x, y, cell, cell, ink ? Color::DarkGray : Color::LightGray);
      renderer.drawRect(x, y, cell, cell, ink);
      return;
    case 3:
      for (int row = 0; row < cell; ++row) {
        for (int col = 0; col < cell; ++col) {
          if ((col % 2) == 0 || (row % 2) == 0) renderer.drawPixel(x + col, y + row, ink);
        }
      }
      renderer.drawRect(x, y, cell, cell, ink);
      return;
    default:
      renderer.fillRect(x, y, cell, cell, ink);
      return;
  }
}

void drawGrid(const GfxRenderer& renderer, const int originX, const int originY, const ReadingHeatmap::GridLayout& lay,
              const uint32_t firstSunday, const uint32_t todayYmd, const bool ink) {
  for (int week = 0; week < lay.weeks; ++week) {
    for (int weekday = 0; weekday < 7; ++weekday) {
      const uint32_t ymd = ReadingCalendar::addDays(firstSunday, week * 7 + weekday);
      if (ymd > todayYmd) continue;
      const int x = originX + week * lay.colStep;
      const int y = originY + weekday * lay.rowStep;
      fillIntensity(renderer, x, y, lay.cell, ReadingCalendar::intensity(READING_LOG.pagesOn(ymd)), ink);
      if (ymd == todayYmd) {
        const int ox = x > 0 ? x - 1 : x;
        const int oy = y > 0 ? y - 1 : y;
        const int ow = lay.cell + (x > 0 ? 2 : 1);
        const int oh = lay.cell + (y > 0 ? 2 : 1);
        renderer.drawRect(ox, oy, ow, oh, ink);
      }
    }
  }
}

}  // namespace

namespace ReadingHeatmap {

bool localToday(uint32_t& ymd) {
  uint16_t year = 0;
  uint8_t month = 0, day = 0;
  if (!halClock.getDate(year, month, day, SETTINGS.clockUtcOffsetQ)) return false;
  ymd = ReadingCalendar::packYmd(year, month, day);
  return true;
}

GridLayout monthLayout(const int innerW, const int maxH, const uint32_t todayYmd) {
  (void)todayYmd;
  GridLayout lay;
  lay.cell = pickCellForHeight(maxH);
  if (lay.cell <= 0) {
    lay.weeks = 0;
    return lay;
  }
  const int step = cellStep(lay.cell);
  lay.rowStep = step;
  const int fitW = std::max(lay.cell, innerW);
  lay.weeks = std::max(1, (fitW + (step - lay.cell)) / step);
  if (lay.weeks > 1) {
    lay.colStep = (fitW - lay.cell) / (lay.weeks - 1);
    if (lay.colStep < step) lay.colStep = step;
  } else {
    lay.colStep = step;
  }
  lay.width = lay.cell + (lay.weeks - 1) * lay.colStep;
  lay.height = 7 * step - (step - lay.cell);
  return lay;
}

void drawMonthGrid(GfxRenderer& renderer, const Rect rect, const uint32_t todayYmd, const bool ink) {
  if (rect.width <= 0 || rect.height <= 0) return;
  const GridLayout lay = monthLayout(rect.width, rect.height, todayYmd);
  if (lay.cell <= 0 || lay.weeks <= 0) return;
  const uint32_t firstSunday = sundayOnOrBefore(ReadingCalendar::addDays(todayYmd, -7 * (lay.weeks - 1)));
  drawGrid(renderer, rect.x, rect.y, lay, firstSunday, todayYmd, ink);
}

}  // namespace ReadingHeatmap
