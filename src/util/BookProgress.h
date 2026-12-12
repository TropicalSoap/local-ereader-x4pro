#pragma once

#include <cstdint>
#include <string>

// Where the reader left a book, from its progress file.
struct BookPosition {
  int percent = -1;  // whole book, 0-100; -1 when unknown
  int page = 0;      // 1-based page on screen; 0 when unknown
  int pages = 0;     // pages in that span (the chapter for EPUB, the book otherwise)
  bool inChapter = false;
  uint32_t pagesLeft = 0;  // estimate for the whole book, valid when hasPagesLeft
  bool hasPagesLeft = false;
};

// Saved reading position. Never builds reading caches. False when unavailable.
bool loadBookPosition(const std::string& path, BookPosition& out);

// Saved reading percentage, or -1 when unavailable. Never builds reading caches.
int loadBookProgress(const std::string& path);
