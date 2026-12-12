#include "HighlightUtil.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>

std::string HighlightUtil::getHighlightsDir() { return "/.crosspoint/highlights/"; }

namespace {
std::string pathHash8(const std::string& bookPath) {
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

std::string sanitizedBookStem(const std::string& bookPath) {
  std::string bookName = bookPath;
  if (!bookName.empty() && bookName[0] == '/') bookName.erase(0, 1);
  std::replace(bookName.begin(), bookName.end(), '/', '_');
  std::replace(bookName.begin(), bookName.end(), '\\', '_');
  const size_t lastDot = bookName.find_last_of('.');
  if (lastDot != std::string::npos) bookName.erase(lastDot);
  return bookName;
}

std::string bookPathWithoutExtension(const std::string& bookPath) {
  const size_t lastDot = bookPath.find_last_of('.');
  const size_t lastSlash = bookPath.find_last_of('/');
  if (lastDot != std::string::npos && (lastSlash == std::string::npos || lastDot > lastSlash)) {
    return bookPath.substr(0, lastDot);
  }
  return bookPath;
}
}  // namespace

std::string HighlightUtil::getLegacyCanonicalPath(const std::string& bookPath) {
  return getHighlightsDir() + sanitizedBookStem(bookPath) + ".json";
}

std::string HighlightUtil::getCanonicalPath(const std::string& bookPath) {
  return getHighlightsDir() + pathHash8(bookPath) + "_" + sanitizedBookStem(bookPath) + ".json";
}

std::string HighlightUtil::getSidecarJsonPath(const std::string& bookPath) {
  return bookPathWithoutExtension(bookPath) + ".highlights.json";
}

std::string HighlightUtil::getSidecarMarkdownPath(const std::string& bookPath) {
  return bookPathWithoutExtension(bookPath) + ".highlights.md";
}

std::string HighlightUtil::getVaultPath() { return getHighlightsDir() + "all.md"; }

std::string HighlightUtil::sanitizeQuote(std::string quote) {
  std::replace_if(quote.begin(), quote.end(), [](unsigned char ch) { return std::isspace(ch) != 0; }, ' ');
  quote.erase(std::unique(quote.begin(), quote.end(), [](char a, char b) { return a == ' ' && b == ' '; }),
              quote.end());
  if (!quote.empty() && quote.front() == ' ') quote.erase(quote.begin());
  if (!quote.empty() && quote.back() == ' ') quote.pop_back();
  constexpr size_t kMaxQuote = 480;
  if (quote.size() > kMaxQuote) {
    size_t cut = kMaxQuote;
    // Never split a multibyte UTF-8 sequence: step back past continuation bytes.
    while (cut > 0 && (static_cast<unsigned char>(quote[cut]) & 0xC0) == 0x80) {
      --cut;
    }
    quote.resize(cut);
  }
  return quote;
}
