#include <LayoutProbe.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {
// Half-open logical box.
struct Box {
  int x0;
  int y0;
  int x1;
  int y1;
};

struct Element {
  uint32_t seq;
  layoutProbe::Kind kind;
  layoutProbe::Color color;
  // Drawn bounds; for text, the union of its glyph ink boxes.
  Box rect;
  int lineWidth;
  int fontId;
  std::string text;
  layoutProbe::Clip clip;
  std::vector<Box> glyphs;
  bool overlay;
};

const bool enabled = [] {
  const char* env = std::getenv("AURELIUS_SIM_LAYOUT");
  return !(env && std::strcmp(env, "0") == 0);
}();

std::mutex mu;
std::vector<Element> elements;
// Battery icons in draw order; `after` is the sequence number the next element will get, so an
// element with seq >= after was drawn later.
struct Battery {
  uint32_t after;
  Box box;
};
std::vector<Battery> batteries;
uint32_t nextSeq = 0;
int frameOrientation = 0;
int screenWidth = 480;
int screenHeight = 800;
thread_local int depth = 0;
thread_local int overlayDepth = 0;
thread_local bool textOpen = false;
thread_local uint32_t textSeq = 0;
thread_local bool lastGlyphFromPixels = false;
uint32_t pixelRunSeq = UINT32_MAX;

bool isEmpty(const Box& b) { return b.x0 >= b.x1 || b.y0 >= b.y1; }

Box intersect(const Box& a, const Box& b) {
  return Box{std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1)};
}

bool contains(const Box& outer, const Box& inner) {
  return inner.x0 >= outer.x0 && inner.y0 >= outer.y0 && inner.x1 <= outer.x1 && inner.y1 <= outer.y1;
}

void addGlyph(Element& e, const Box& g) {
  e.rect = e.glyphs.empty() ? g
                            : Box{std::min(e.rect.x0, g.x0), std::min(e.rect.y0, g.y0), std::max(e.rect.x1, g.x1),
                                  std::max(e.rect.y1, g.y1)};
  e.glyphs.push_back(g);
}

Element* openText() {
  if (!textOpen) return nullptr;
  for (auto it = elements.rbegin(); it != elements.rend(); ++it) {
    if (it->seq == textSeq) return &*it;
  }
  return nullptr;
}

Box visible(const Element& e) {
  return intersect(intersect(e.rect, Box{e.clip.left, e.clip.top, e.clip.right, e.clip.bottom}),
                   Box{0, 0, screenWidth, screenHeight});
}

void eraseCoveredBy(const Box& painted) {
  if (isEmpty(painted)) return;
  elements.erase(std::remove_if(elements.begin(), elements.end(),
                                [&](const Element& e) {
                                  if (textOpen && e.seq == textSeq) return false;
                                  const Box shown = visible(e);
                                  return !isEmpty(shown) && contains(painted, shown);
                                }),
                 elements.end());
}

const char* kindName(layoutProbe::Kind kind) {
  switch (kind) {
    case layoutProbe::Kind::Text:
      return "text";
    case layoutProbe::Kind::Fill:
      return "fill";
    case layoutProbe::Kind::Stroke:
      return "stroke";
    case layoutProbe::Kind::Line:
      return "line";
    case layoutProbe::Kind::Image:
      return "image";
  }
  return "unknown";
}

const char* colorName(layoutProbe::Color color) {
  switch (color) {
    case layoutProbe::Black:
      return "black";
    case layoutProbe::White:
      return "white";
    case layoutProbe::Gray:
      return "gray";
    case layoutProbe::Mixed:
      return "mixed";
  }
  return "mixed";
}

void writeJsonString(FILE* out, const std::string& s) {
  std::fputc('"', out);
  for (const unsigned char c : s) {
    if (c == '"' || c == '\\') {
      std::fputc('\\', out);
      std::fputc(c, out);
    } else if (c < 0x20) {
      std::fprintf(out, "\\u%04x", c);
    } else {
      std::fputc(c, out);
    }
  }
  std::fputc('"', out);
}
}  // namespace

namespace layoutProbe {

Scope::Scope(const bool active, const Kind kind, const int x, const int y, const int w, const int h, const Color color,
             const Clip clip, const int lineWidth, const char* text, const int fontId) {
  const bool outermost = depth == 0;
  ++depth;
  if (!enabled || !active || !outermost) return;
  open = true;
  std::lock_guard<std::mutex> lock(mu);
  Element e{nextSeq++,        kind, color, Box{x, y, x + w, y + h}, lineWidth, fontId,
            text ? text : "", clip, {},    overlayDepth > 0};
  if (kind == Kind::Fill) eraseCoveredBy(visible(e));
  if (kind == Kind::Text) {
    textOpen = true;
    textSeq = e.seq;
    lastGlyphFromPixels = false;
  }
  elements.push_back(std::move(e));
}

Scope::~Scope() {
  --depth;
  if (!open || !textOpen) return;
  std::lock_guard<std::mutex> lock(mu);
  const uint32_t seq = textSeq;
  textOpen = false;
  elements.erase(std::remove_if(elements.begin(), elements.end(),
                                [seq](const Element& e) { return e.seq == seq && e.glyphs.empty(); }),
                 elements.end());
}

OverlayScope::OverlayScope() { ++overlayDepth; }

OverlayScope::~OverlayScope() { --overlayDepth; }

void glyph(const uint8_t* bitmap, const int width, const int height, const bool twoBit, const int x, const int y,
           const int dxX, const int dxY, const int dyX, const int dyY) {
  if (!enabled || !textOpen || !bitmap) return;
  int minX = width;
  int minY = height;
  int maxX = -1;
  int maxY = -1;
  for (int gy = 0; gy < height; ++gy) {
    for (int gx = 0; gx < width; ++gx) {
      const int pos = gy * width + gx;
      const bool ink =
          twoBit ? ((bitmap[pos >> 2] >> (6 - (pos & 3) * 2)) & 3) != 0 : ((bitmap[pos >> 3] >> (7 - (pos & 7))) & 1);
      if (!ink) continue;
      minX = std::min(minX, gx);
      minY = std::min(minY, gy);
      maxX = std::max(maxX, gx);
      maxY = std::max(maxY, gy);
    }
  }
  if (maxX < 0) return;
  const int ax = x + minX * dxX + minY * dyX;
  const int ay = y + minX * dxY + minY * dyY;
  const int bx = x + maxX * dxX + maxY * dyX;
  const int by = y + maxX * dxY + maxY * dyY;
  std::lock_guard<std::mutex> lock(mu);
  Element* e = openText();
  if (!e) return;
  addGlyph(*e, Box{std::min(ax, bx), std::min(ay, by), std::max(ax, bx) + 1, std::max(ay, by) + 1});
  lastGlyphFromPixels = false;
}

void glyphPixel(const int x, const int y) {
  if (!enabled || !textOpen) return;
  std::lock_guard<std::mutex> lock(mu);
  Element* e = openText();
  if (!e) return;
  if (lastGlyphFromPixels && !e->glyphs.empty()) {
    Box& last = e->glyphs.back();
    if (x >= last.x0 - 1 && x <= last.x1 && y >= last.y0 - 1 && y <= last.y1) {
      last = Box{std::min(last.x0, x), std::min(last.y0, y), std::max(last.x1, x + 1), std::max(last.y1, y + 1)};
      e->rect = Box{std::min(e->rect.x0, x), std::min(e->rect.y0, y), std::max(e->rect.x1, x + 1),
                    std::max(e->rect.y1, y + 1)};
      return;
    }
  }
  addGlyph(*e, Box{x, y, x + 1, y + 1});
  lastGlyphFromPixels = true;
}

void pixel(const int x, const int y, const bool black) {
  if (!enabled || depth > 0) return;
  std::lock_guard<std::mutex> lock(mu);
  if (!elements.empty() && elements.back().seq == pixelRunSeq) {
    // One uninterrupted burst is one painted picture; a burst wider or taller
    // than any icon, or one that skips a blank row, is the next picture.
    Element& run = elements.back();
    constexpr int kMaxSpan = 64;
    const Box grown{std::min(run.rect.x0, x), std::min(run.rect.y0, y), std::max(run.rect.x1, x + 1),
                    std::max(run.rect.y1, y + 1)};
    const bool touches = y >= run.rect.y0 - 1 && y <= run.rect.y1;
    if (touches && grown.x1 - grown.x0 <= kMaxSpan && grown.y1 - grown.y0 <= kMaxSpan) {
      run.rect = grown;
      return;
    }
  }
  pixelRunSeq = nextSeq;
  elements.push_back(Element{nextSeq++,
                             Kind::Image,
                             black ? Black : White,
                             Box{x, y, x + 1, y + 1},
                             1,
                             0,
                             "",
                             Clip{0, 0, screenWidth, screenHeight},
                             {},
                             overlayDepth > 0});
}

void battery(const int x, const int y, const int w, const int h) {
  if (!enabled) return;
  std::lock_guard<std::mutex> lock(mu);
  batteries.push_back(Battery{nextSeq, Box{x, y, x + w, y + h}});
}

void clear(const int width, const int height, const int orientation) {
  if (!enabled) return;
  std::lock_guard<std::mutex> lock(mu);
  elements.clear();
  batteries.clear();
  screenWidth = width;
  screenHeight = height;
  frameOrientation = orientation;
}

}  // namespace layoutProbe

bool aureliusWriteLayoutJson(const char* path, const int width, const int height, const int orientation,
                             const char* activity) {
  if (!enabled) return true;
  FILE* out = std::fopen(path, "w");
  if (!out) return false;
  std::lock_guard<std::mutex> lock(mu);
  std::fprintf(out, "{\"width\":%d,\"height\":%d,\"orientation\":%d,\"frameOrientation\":%d,\"activity\":", width,
               height, orientation, frameOrientation);
  writeJsonString(out, activity ? activity : "");
  std::fputs(",\"elements\":[", out);
  bool firstElement = true;
  for (const auto& e : elements) {
    const Box& b = e.rect;
    std::fprintf(out, "%s\n{\"seq\":%u,\"kind\":\"%s\",\"color\":\"%s\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"lw\":%d",
                 firstElement ? "" : ",", e.seq, kindName(e.kind), colorName(e.color), b.x0, b.y0, b.x1 - b.x0,
                 b.y1 - b.y0, e.lineWidth);
    firstElement = false;
    std::fprintf(out, ",\"clip\":[%d,%d,%d,%d]", e.clip.left, e.clip.top, e.clip.right, e.clip.bottom);
    if (e.overlay) std::fputs(",\"overlay\":true", out);
    if (e.kind == layoutProbe::Kind::Text) {
      std::fprintf(out, ",\"font\":%d,\"text\":", e.fontId);
      writeJsonString(out, e.text);
      std::fputs(",\"glyphs\":[", out);
      for (size_t i = 0; i < e.glyphs.size(); ++i) {
        const Box& g = e.glyphs[i];
        std::fprintf(out, "%s[%d,%d,%d,%d]", i ? "," : "", g.x0, g.y0, g.x1, g.y1);
      }
      std::fputc(']', out);
    }
    std::fputc('}', out);
  }
  // Only visible icons count: one an opaque fill drawn later paints over (the reader footer band
  // repaints the status bar's battery) is not on the page.
  std::fputs("\n],\"batteries\":[", out);
  bool firstBattery = true;
  for (const auto& bat : batteries) {
    const Box& b = bat.box;
    bool covered = false;
    for (const auto& e : elements) {
      if (e.kind == layoutProbe::Kind::Fill && e.seq >= bat.after && e.color != layoutProbe::Gray &&
          e.color != layoutProbe::Mixed && contains(e.rect, b)) {
        covered = true;
        break;
      }
    }
    if (covered) continue;
    std::fprintf(out, "%s[%d,%d,%d,%d]", firstBattery ? "" : ",", b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0);
    firstBattery = false;
  }
  std::fputs("]}\n", out);
  return std::fclose(out) == 0;
}
