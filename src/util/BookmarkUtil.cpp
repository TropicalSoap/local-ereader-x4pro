#include "BookmarkUtil.h"

#include <algorithm>
#include <cstdint>
#include <string>

namespace {
std::string flatStem(const std::string& bookPath) {
  std::string bookName = bookPath;
  if (!bookName.empty() && bookName[0] == '/') bookName.erase(0, 1);
  std::replace(bookName.begin(), bookName.end(), '/', '_');
  std::replace(bookName.begin(), bookName.end(), '\\', '_');
  const size_t lastDot = bookName.find_last_of('.');
  if (lastDot != std::string::npos) bookName.erase(lastDot);
  return bookName;
}

std::string pathHash8(const std::string& bookPath) {
  // One leading slash is not part of the identity. Books/a/b.epub still
  // hashes differently from Books/a_b.epub.
  const char* p = bookPath.c_str();
  if (p[0] == '/') ++p;
  uint32_t hash = 2166136261u;
  for (const auto* c = reinterpret_cast<const unsigned char*>(p); *c; ++c) {
    hash ^= *c;
    hash *= 16777619u;
  }
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out(8, '0');
  for (int i = 7; i >= 0; --i) {
    out[static_cast<size_t>(i)] = kDigits[hash & 0xF];
    hash >>= 4;
  }
  return out;
}
}  // namespace

std::string BookmarkUtil::getBookmarksDir() { return "/.crosspoint/bookmarks/"; }

std::string BookmarkUtil::getLegacyBookmarkPath(const std::string& bookPath) {
  return getBookmarksDir() + flatStem(bookPath) + ".json";
}

std::string BookmarkUtil::getBookmarkPath(const std::string& bookPath) {
  // The hash keeps Books/a/b.epub and Books/a_b.epub from sharing one file.
  return getBookmarksDir() + pathHash8(bookPath) + "_" + flatStem(bookPath) + ".json";
}

std::string BookmarkUtil::sanitizeBookmarkSummary(std::string summary) {
  summary.erase(
      std::unique(summary.begin(), summary.end(), [](char a, char b) { return std::isspace(a) && std::isspace(b); }),
      summary.end());
  summary.erase(std::remove(summary.begin(), summary.end(), '\n'), summary.end());
  summary.erase(summary.begin(),
                std::find_if(summary.begin(), summary.end(), [](unsigned char ch) { return !std::isspace(ch); }));
  summary.erase(
      std::find_if(summary.rbegin(), summary.rend(), [](unsigned char ch) { return !std::isspace(ch); }).base(),
      summary.end());
  if (summary.size() > 72) {
    summary.resize(72);
  }
  return summary;
}
