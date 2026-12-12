#pragma once

#include <cstddef>
#include <cstring>

// OPDS acquisition `type` may carry parameters (`application/epub+zip; ...`).
inline bool opdsTypeIsEpubZip(const char* type) {
  if (!type) return false;
  constexpr char kType[] = "application/epub+zip";
  constexpr size_t kLen = sizeof(kType) - 1;
  if (strncmp(type, kType, kLen) != 0) return false;
  const char c = type[kLen];
  return c == '\0' || c == ';';
}
