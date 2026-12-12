#pragma once

// Host-simulator layout capture. Each outermost draw call is recorded with its
// logical bounds so scripts/sim/layoutcheck.py can assert that no text collides
// with, or is clipped by, another element. Device builds compile it all away.
#ifdef AURELIUS_HOST_SIM

#include <cstdint>

namespace layoutProbe {

enum class Kind : uint8_t { Text, Fill, Stroke, Line, Image };
enum Color : uint8_t { Black = 0, White = 1, Gray = 2, Mixed = 3 };

struct Clip {
  int left;
  int top;
  int right;
  int bottom;
};

// Records one element when `active` and no other scope is open on this thread.
// Nested draw calls made by the recorded one (a rect's lines, a fill's rows)
// are part of it and are not recorded again.
class Scope {
 public:
  Scope(bool active, Kind kind, int x, int y, int w, int h, Color color, Clip clip, int lineWidth = 1,
        const char* text = nullptr, int fontId = 0);
  ~Scope();
  Scope(const Scope&) = delete;
  Scope& operator=(const Scope&) = delete;

 private:
  bool open = false;
};

// Marks everything recorded while it lives as part of an overlay (a popup or
// a bottom sheet) that is allowed to cover what was drawn before it.
class OverlayScope {
 public:
  OverlayScope();
  ~OverlayScope();
  OverlayScope(const OverlayScope&) = delete;
  OverlayScope& operator=(const OverlayScope&) = delete;
};

// Adds the ink bounds of one glyph to the open text element. The frame maps
// glyph pixel (gx, gy) to logical (x + gx * dxX + gy * dyX, y + gx * dxY + gy * dyY).
void glyph(const uint8_t* bitmap, int width, int height, bool twoBit, int x, int y, int dxX, int dxY, int dyX, int dyY);
// Adds one logical ink pixel to the open text element (scaled sup/sub glyphs).
void glyphPixel(int x, int y);
// A pixel drawn outside any recorded call (an icon painted pixel by pixel).
// Neighbouring pixels merge into one image element.
void pixel(int x, int y, bool black);
void clear(int screenWidth, int screenHeight, int orientation);
// One battery indicator (icon and its percent label count as one) drawn at this logical spot.
// scripts/sim/layoutcheck.py fails a frame that carries more than one.
void battery(int x, int y, int w, int h);

}  // namespace layoutProbe

#define LAYOUT_PROBE_JOIN2(a, b) a##b
#define LAYOUT_PROBE_JOIN(a, b) LAYOUT_PROBE_JOIN2(a, b)
#define LAYOUT_PROBE(...) const layoutProbe::Scope LAYOUT_PROBE_JOIN(layoutProbeScope, __LINE__)(__VA_ARGS__)
#define LAYOUT_PROBE_GLYPH(...) layoutProbe::glyph(__VA_ARGS__)
#define LAYOUT_PROBE_GLYPH_PIXEL(x, y) layoutProbe::glyphPixel(x, y)
#define LAYOUT_PROBE_PIXEL(x, y, black) layoutProbe::pixel(x, y, black)
#define LAYOUT_PROBE_CLEAR(w, h, o) layoutProbe::clear(w, h, o)
#define LAYOUT_PROBE_BATTERY(x, y, w, h) layoutProbe::battery(x, y, w, h)
#define LAYOUT_PROBE_OVERLAY() const layoutProbe::OverlayScope LAYOUT_PROBE_JOIN(layoutProbeOverlay, __LINE__)
// One image element for a picture a caller paints pixel by pixel or run by run.
#define LAYOUT_PROBE_IMAGE(renderer, x, y, w, h)                                                                      \
  const auto LAYOUT_PROBE_JOIN(layoutProbeClip, __LINE__) = (renderer).getClipRect();                                 \
  LAYOUT_PROBE((renderer).getRenderMode() == GfxRenderer::BW, layoutProbe::Kind::Image, x, y, w, h,                   \
               layoutProbe::Mixed,                                                                                    \
               layoutProbe::Clip{                                                                                     \
                   LAYOUT_PROBE_JOIN(layoutProbeClip, __LINE__)[0], LAYOUT_PROBE_JOIN(layoutProbeClip, __LINE__)[1],  \
                   LAYOUT_PROBE_JOIN(layoutProbeClip, __LINE__)[0] + LAYOUT_PROBE_JOIN(layoutProbeClip, __LINE__)[2], \
                   LAYOUT_PROBE_JOIN(layoutProbeClip, __LINE__)[1] + LAYOUT_PROBE_JOIN(layoutProbeClip, __LINE__)[3]})

#else

#define LAYOUT_PROBE(...) ((void)0)
#define LAYOUT_PROBE_GLYPH(...) ((void)0)
#define LAYOUT_PROBE_GLYPH_PIXEL(x, y) ((void)0)
#define LAYOUT_PROBE_PIXEL(x, y, black) ((void)0)
#define LAYOUT_PROBE_CLEAR(w, h, o) ((void)0)
#define LAYOUT_PROBE_BATTERY(x, y, w, h) ((void)0)
#define LAYOUT_PROBE_OVERLAY() ((void)0)
#define LAYOUT_PROBE_IMAGE(renderer, x, y, w, h) ((void)0)

#endif
