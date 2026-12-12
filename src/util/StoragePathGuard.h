#pragma once

#include <string_view>

// Shared SD path policy for HTTP and WebDAV. A path is protected when any
// segment is hidden (leading '.') or a named system folder. Checking only the
// last segment lets `/.crosspoint/wifi.json` through.
inline bool isProtectedStorageSegment(const std::string_view segment) {
  if (segment.empty()) return false;
  if (segment.front() == '.') return true;
  return segment == "System Volume Information" || segment == "XTCache";
}

inline bool isProtectedStoragePath(const std::string_view path) {
  size_t i = 0;
  while (i < path.size()) {
    if (path[i] == '/') {
      ++i;
      continue;
    }
    size_t j = path.find('/', i);
    if (j == std::string_view::npos) j = path.size();
    if (isProtectedStorageSegment(path.substr(i, j - i))) return true;
    i = j + 1;
  }
  return false;
}
