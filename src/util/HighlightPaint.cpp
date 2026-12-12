#include "HighlightPaint.h"

#include <EpdFontFamily.h>
#include <Epub/Page.h>
#include <GfxRenderer.h>

#include <cctype>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "HighlightSpan.h"
#include "HighlightUtil.h"

namespace {
constexpr int SLOP = 2;

struct WordBox {
  int16_t x;
  int16_t y;
  int16_t width;
  uint16_t row;
  const char* text;
  EpdFontFamily::Style style;
  uint16_t textOff;
  uint16_t textLen;
  uint16_t selOff;
};

struct LaidOutWords {
  std::vector<WordBox> words;
  std::string pageText;
  std::string selText;
  int lineHeight = 0;
};

struct SpanRect {
  int x;
  int y;
  int w;
  int h;
};

bool isSelectableToken(const char* text) {
  for (const uint8_t* p = reinterpret_cast<const uint8_t*>(text); *p != 0; p++) {
    if (*p < 0x80) {
      if (std::isalnum(*p)) return true;
    } else if (*p == 0xE2 && (p[1] == 0x80 || p[1] == 0x81)) {
      if (p[2] == 0) break;
      p += 2;
    } else {
      return true;
    }
  }
  return false;
}

bool layoutWords(const GfxRenderer& renderer, const Page& page, const int fontId, const int marginLeft,
                 const int marginTop, LaidOutWords& laid) {
  laid.words.reserve(128);
  laid.pageText.reserve(2048);
  laid.selText.reserve(2048);
  uint8_t styleMask = 0;
  uint16_t row = 0;
  laid.lineHeight = renderer.getLineHeight(fontId);

  for (const auto& element : page.elements) {
    if (element->getTag() != TAG_PageLine) continue;
    const auto* line = static_cast<const PageLine*>(element.get());
    const auto& block = line->getBlock();
    if (!block || !block->valid()) continue;

    bool rowHasWords = false;
    const int ascender = renderer.getFontAscenderSize(fontId);
    const int rubyShift = block->getRubyShift(ascender);
    for (uint16_t i = 0; i < block->wordCount(); i++) {
      const char* text = block->wordText(i);
      if (text == nullptr || text[0] == '\0') continue;

      WordBox box;
      box.x = static_cast<int16_t>(line->xPos + block->wordXpos(i) + marginLeft);
      box.y = static_cast<int16_t>(line->yPos + marginTop + rubyShift);
      box.style = block->wordStyle(i);
      box.width = 0;
      box.row = row;
      box.text = text;
      if (!laid.pageText.empty()) laid.pageText.push_back(' ');
      box.textOff = static_cast<uint16_t>(laid.pageText.size());
      box.textLen = static_cast<uint16_t>(std::strlen(text));
      if (isSelectableToken(text)) {
        if (!laid.selText.empty()) laid.selText.push_back(' ');
        box.selOff = static_cast<uint16_t>(laid.selText.size());
        laid.selText.append(text);
      } else {
        box.selOff = 0xffff;
      }
      laid.words.push_back(box);
      rowHasWords = true;
      laid.pageText.append(text);
      styleMask |= static_cast<uint8_t>(1u << (static_cast<uint8_t>(box.style) & 0x03));
    }
    if (rowHasWords) row++;
  }
  if (laid.words.empty() || laid.pageText.empty()) return false;

  if (styleMask == 0) styleMask = 0x01;
  renderer.ensureSdCardFontReady(fontId, laid.pageText.c_str(), styleMask);
  for (auto& word : laid.words) {
    word.width = static_cast<int16_t>(renderer.getTextAdvanceX(fontId, word.text, word.style));
  }
  return true;
}

bool rowSpanRect(const std::vector<WordBox>& words, const int from, const int to, const int lineHeight,
                 SpanRect& rect) {
  int left = words[from].x;
  int right = words[from].x + words[from].width;
  for (int i = from; i <= to; i++) {
    if (words[i].x < left) left = words[i].x;
    const int r = words[i].x + words[i].width;
    if (r > right) right = r;
  }
  int hx = left - SLOP;
  int hy = words[from].y - SLOP;
  int hw = right - left + SLOP * 2;
  int hh = lineHeight + SLOP * 2;
  if (hx < 0) {
    hw += hx;
    hx = 0;
  }
  if (hy < 0) {
    hh += hy;
    hy = 0;
  }
  rect.x = hx;
  rect.y = hy;
  rect.w = hw;
  rect.h = hh;
  return hw > 0 && hh > 0;
}

void fillRowSpan(const GfxRenderer& renderer, const std::vector<WordBox>& words, const int from, const int to,
                 const int lineHeight) {
  SpanRect rect;
  if (!rowSpanRect(words, from, to, lineHeight, rect)) return;
  renderer.fillRect(rect.x, rect.y, rect.w, rect.h, true);
}

template <typename Fn>
void forEachRowRun(const std::vector<WordBox>& words, const int a, const int b, Fn&& visit) {
  if (a < 0 || b < a || b >= static_cast<int>(words.size())) return;
  int runStart = a;
  for (int i = a; i <= b; i++) {
    if (i == b || words[i + 1].row != words[i].row) {
      visit(runStart, i);
      runStart = i + 1;
    }
  }
}

void invertRange(GfxRenderer& renderer, const std::vector<WordBox>& words, const int a, const int b, const int fontId,
                 const int lineHeight) {
  forEachRowRun(words, a, b, [&](const int from, const int to) { fillRowSpan(renderer, words, from, to, lineHeight); });
  if (a < 0 || b < a || b >= static_cast<int>(words.size())) return;
  for (int i = a; i <= b; i++) {
    renderer.drawText(fontId, words[i].x, words[i].y, words[i].text, false, words[i].style);
  }
}

template <typename Fn>
bool forEachQuoteMatch(const std::vector<WordBox>& words, const std::string& hay, const std::string& needle,
                       const bool selectableOnly, Fn&& visit) {
  if (needle.empty() || needle.size() > hay.size()) return false;
  bool any = false;
  size_t from = 0;
  while (from + needle.size() <= hay.size()) {
    const size_t at = hay.find(needle, from);
    if (at == std::string::npos) break;
    const size_t end = at + needle.size();
    const bool startOk = (at == 0 || hay[at - 1] == ' ');
    const bool endOk = (end == hay.size() || hay[end] == ' ');
    if (!startOk || !endOk) {
      from = at + 1;
      continue;
    }
    int a = -1;
    int b = -1;
    for (int i = 0; i < static_cast<int>(words.size()); i++) {
      const uint16_t off = selectableOnly ? words[i].selOff : words[i].textOff;
      if (selectableOnly && off == 0xffff) continue;
      const size_t wordEnd = static_cast<size_t>(off) + words[i].textLen;
      if (wordEnd > at && off < end) {
        if (a < 0) a = i;
        b = i;
      }
    }
    visit(a, b);
    any = true;
    from = end;
  }
  return any;
}
}  // namespace

void HighlightPaint::drawQuotes(GfxRenderer& renderer, const Page& page, const int fontId, const int marginLeft,
                                const int marginTop, const std::vector<std::string>& quotes) {
  if (quotes.empty()) return;

  LaidOutWords laid;
  if (!layoutWords(renderer, page, fontId, marginLeft, marginTop, laid)) return;

  for (const auto& raw : quotes) {
    const std::string needle = HighlightUtil::sanitizeQuote(raw);
    const auto paint = [&](const std::string& hay, const bool selectableOnly) {
      return forEachQuoteMatch(laid.words, hay, needle, selectableOnly, [&](const int a, const int b) {
        invertRange(renderer, laid.words, a, b, fontId, laid.lineHeight);
      });
    };
    if (!paint(laid.pageText, false)) paint(laid.selText, true);
  }
}

int HighlightPaint::quoteAt(const GfxRenderer& renderer, const Page& page, const int fontId, const int marginLeft,
                            const int marginTop, const std::string* const* quotes, const size_t quoteCount, const int x,
                            const int y) {
  if (quoteCount == 0 || quotes == nullptr) return -1;

  LaidOutWords laid;
  if (!layoutWords(renderer, page, fontId, marginLeft, marginTop, laid)) return -1;

  std::vector<HighlightSpan> spans;
  spans.reserve(quoteCount * 4);
  for (size_t qi = 0; qi < quoteCount; qi++) {
    if (quotes[qi] == nullptr) continue;
    const std::string needle = HighlightUtil::sanitizeQuote(*quotes[qi]);
    const auto collect = [&](const std::string& hay, const bool selectableOnly) {
      return forEachQuoteMatch(laid.words, hay, needle, selectableOnly, [&](const int a, const int b) {
        if (a < 0 || b < a) return;
        const uint16_t wordCount = static_cast<uint16_t>(b - a + 1);
        forEachRowRun(laid.words, a, b, [&](const int from, const int to) {
          SpanRect rect;
          if (!rowSpanRect(laid.words, from, to, laid.lineHeight, rect)) return;
          HighlightSpan span;
          span.quoteIndex = static_cast<uint16_t>(qi);
          span.wordCount = wordCount;
          span.x = static_cast<int16_t>(rect.x);
          span.y = static_cast<int16_t>(rect.y);
          span.w = static_cast<int16_t>(rect.w);
          span.h = static_cast<int16_t>(rect.h);
          spans.push_back(span);
        });
      });
    };
    if (!collect(laid.pageText, false)) collect(laid.selText, true);
  }
  return pickHighlightQuote(spans.data(), spans.size(), x, y);
}
