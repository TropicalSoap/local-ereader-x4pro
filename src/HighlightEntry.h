#pragma once
#include <cstdint>
#include <string>

// A highlight is a quote from a page, stored as a file the user owns.
// Position fields match BookmarkEntry so jump-to-highlight reuses the same
// progress resolver (xpath / visible offset).
struct HighlightEntry {
  std::string xpath;
  std::string quote;
  float percentage = 0.0f;

  uint16_t computedSpineIndex = 0;
  uint16_t computedChapterPageCount = 0;
  uint16_t computedChapterProgress = 0;

  bool hasVisibleTextOffset = false;
  uint32_t visibleTextOffset = 0;
};
