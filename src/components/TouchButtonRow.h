#pragma once

// Draws and hit-tests the shared TouchButtons row. Both sides use
// TouchButtons::slot, so the drawn button and its tap target are the same box.
// Touch boards only: physical-button boards keep their hint bar.

#include <GfxRenderer.h>

#include "AureliusHud.h"
#include "MappedInputManager.h"
#include "TouchButtons.h"

namespace TouchButtons {

// primary: index drawn filled (the main action), or -1 for all framed.
inline void draw(GfxRenderer& renderer, const MappedInputManager& input, const char* const* labels, int count,
                 int primary, bool ink = true) {
  if (!input.hasTouch()) return;
  const int w = renderer.getScreenWidth();
  const int h = renderer.getScreenHeight();
  const int font = AureliusHud::font12();
  const int fontH = renderer.getLineHeight(font);
  for (int i = 0; i < count; ++i) {
    const Box b = slot(w, h, count, i);
    const bool filled = i == primary;
    if (filled) {
      renderer.fillRect(b.x, b.y, b.w, b.h, ink);
      renderer.drawRect(b.x + 4, b.y + 4, b.w - 8, b.h - 8, !ink);  // inset line: the primary pill
    } else {
      renderer.fillRect(b.x, b.y, b.w, b.h, !ink);  // clear anything drawn underneath
      renderer.drawRect(b.x, b.y, b.w, b.h, 2, ink);
    }
    char fit[48];
    AureliusHud::fitText(renderer, font, labels[i], fit, sizeof(fit), b.w - 24);
    const int tx = b.x + (b.w - renderer.getTextWidth(font, fit)) / 2;
    const int ty = b.y + (b.h - fontH) / 2;
    renderer.drawText(font, tx, ty, fit, filled ? !ink : ink);
    if (filled) renderer.drawText(font, tx + 1, ty, fit, !ink);  // double strike: bold
  }
}

// Index of the row button tapped this frame, or -1. Non-consuming, like
// MappedInputManager::wasScreenTapped.
inline int tapped(const GfxRenderer& renderer, const MappedInputManager& input, int count) {
  if (!input.hasTouch()) return -1;
  int x = 0;
  int y = 0;
  if (!input.wasScreenTapped(x, y)) return -1;
  return hit(renderer.getScreenWidth(), renderer.getScreenHeight(), count, x, y);
}

}  // namespace TouchButtons
