#pragma once
#include <string>

class BookmarkUtil {
 public:
  static std::string getBookmarksDir();
  static std::string getBookmarkPath(const std::string& bookPath);
  // Flat name used before the path hash. Load tries this once so existing
  // bookmarks still open.
  static std::string getLegacyBookmarkPath(const std::string& bookPath);
  static std::string sanitizeBookmarkSummary(std::string summary);
};
