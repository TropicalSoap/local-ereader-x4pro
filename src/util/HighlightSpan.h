#pragma once

#include <cstddef>
#include <cstdint>

struct HighlightSpan {
  uint16_t quoteIndex;
  uint16_t wordCount;
  int16_t x, y, w, h;
};

inline int pickHighlightQuote(const HighlightSpan* spans, const size_t count, const int x, const int y) {
  int bestQuote = -1;
  uint16_t bestWords = 0;
  for (size_t i = 0; i < count; i++) {
    const HighlightSpan& span = spans[i];
    if (span.w <= 0 || span.h <= 0) continue;
    const int left = span.x;
    const int top = span.y;
    if (x < left || y < top) continue;
    if (x >= left + span.w || y >= top + span.h) continue;
    if (bestQuote < 0 || span.wordCount < bestWords || (span.wordCount == bestWords && span.quoteIndex < bestQuote)) {
      bestQuote = span.quoteIndex;
      bestWords = span.wordCount;
    }
  }
  return bestQuote;
}
