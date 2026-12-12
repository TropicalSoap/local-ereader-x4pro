#pragma once
#include <string>

class HighlightUtil {
 public:
  static std::string getHighlightsDir();
  // Canonical store under /.crosspoint/highlights/.
  static std::string getCanonicalPath(const std::string& bookPath);
  // Flat name used before the path hash. Load tries this once.
  static std::string getLegacyCanonicalPath(const std::string& bookPath);
  // Old beside-book copies. Load still imports them. New saves do not write them.
  static std::string getSidecarJsonPath(const std::string& bookPath);
  static std::string getSidecarMarkdownPath(const std::string& bookPath);
  // One notebook for every book under /.crosspoint/highlights/all.md.
  static std::string getVaultPath();
  static std::string sanitizeQuote(std::string quote);
};
