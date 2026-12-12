#pragma once

#include <algorithm>
#include <cctype>
#include <cstring>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

// A highlight export sitting next to a book: "Title.highlights.json" or
// "Title.highlights.md".
// Move loose books from the card root into /Books and drop highlight sidecars
// once their quotes are in /.crosspoint/highlights/. One pass. Returns false
// when the walk hit its cap before the tree was finished.
void libraryShelfRootBooks();
bool librarySweepSidecars();
bool libraryTidy();

inline bool shelfEndsWith(const std::string_view name, const char* suffix) {
  const size_t n = std::strlen(suffix);
  if (name.size() < n) return false;
  for (size_t i = 0; i < n; i++) {
    const auto a = static_cast<unsigned char>(name[name.size() - n + i]);
    const auto b = static_cast<unsigned char>(suffix[i]);
    if (std::tolower(a) != std::tolower(b)) return false;
  }
  return true;
}

inline bool isHighlightSidecarName(const std::string_view name) {
  return shelfEndsWith(name, ".highlights.json") || shelfEndsWith(name, ".highlights.md");
}

inline std::string sidecarBookStem(const std::string_view name) {
  if (!isHighlightSidecarName(name)) return {};
  const char* suffix = shelfEndsWith(name, ".highlights.json") ? ".highlights.json" : ".highlights.md";
  return std::string(name.substr(0, name.size() - std::strlen(suffix)));
}

inline bool stemStartsWith(const std::string_view stem, const char* prefix) {
  const size_t n = std::strlen(prefix);
  if (stem.size() < n) return false;
  for (size_t i = 0; i < n; i++) {
    if (std::tolower(static_cast<unsigned char>(stem[i])) != prefix[i]) return false;
  }
  return true;
}

// Device logs, including the "(2)" name the shelf would invent on a collision.
inline bool isCrashReportName(const std::string_view name) {
  if (!shelfEndsWith(name, ".txt")) return false;
  const size_t dot = name.rfind('.');
  if (dot == std::string_view::npos) return false;
  const std::string_view stem = name.substr(0, dot);
  if (stem.size() == 12 && stemStartsWith(stem, "crash_report")) return true;
  if (stemStartsWith(stem, "crash_report (")) return true;
  if (stem.size() == 17 && stemStartsWith(stem, "crash_report.prev")) return true;
  if (stemStartsWith(stem, "crash_report.prev (")) return true;
  return false;
}

inline bool isLooseBookName(const std::string_view name) {
  if (name.empty() || isHighlightSidecarName(name) || isCrashReportName(name)) return false;
  return shelfEndsWith(name, ".epub") || shelfEndsWith(name, ".xtc") || shelfEndsWith(name, ".xtch") ||
         shelfEndsWith(name, ".txt") || shelfEndsWith(name, ".md");
}

// The per-book cache folder name prefix: Epub uses "epub_" (lib/Epub), Xtc "xtc_" (lib/Xtc/Xtc.h) for .xtc
// and .xtch, Txt "txt_" (lib/Txt/Txt.cpp) for .txt and .md. Each hashes the full book path, so a moved
// book needs its folder renamed under ITS prefix or it reopens at page 1.
inline const char* shelfCachePrefix(const std::string_view path) {
  if (shelfEndsWith(path, ".xtc") || shelfEndsWith(path, ".xtch")) return "xtc_";
  if (shelfEndsWith(path, ".txt") || shelfEndsWith(path, ".md")) return "txt_";
  return "epub_";
}

inline std::string shelfCacheDir(const std::string& path) {
  return std::string("/.crosspoint/") + shelfCachePrefix(path) + std::to_string(std::hash<std::string>{}(path));
}

inline std::string shelfFileName(const std::string_view filename, const std::vector<std::string>& taken) {
  auto takenHas = [&](const std::string& candidate) {
    return std::any_of(taken.begin(), taken.end(), [&](const std::string& existing) { return existing == candidate; });
  };
  const std::string name(filename);
  if (!takenHas(name)) return name;
  const size_t dot = name.rfind('.');
  const std::string base = dot == std::string::npos ? name : name.substr(0, dot);
  const std::string ext = dot == std::string::npos ? std::string() : name.substr(dot);
  for (int i = 2; i < 100; i++) {
    const std::string candidate = base + " (" + std::to_string(i) + ")" + ext;
    if (!takenHas(candidate)) return candidate;
  }
  return name;
}
