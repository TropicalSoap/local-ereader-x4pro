#pragma once
#include <string>
#include <vector>

#include "../HighlightEntry.h"

// Per-book highlight persistence. Canonical JSON under /.crosspoint/highlights/,
// plus best-effort sidecar JSON and Markdown next to the book file.
namespace HighlightFile {

constexpr size_t MAX_HIGHLIGHTS = 80;

bool load(const std::string& bookPath, std::vector<HighlightEntry>& highlights);
bool loadSidecar(const std::string& sidecarPath, std::vector<HighlightEntry>& highlights);
bool save(const std::string& bookPath, const std::vector<HighlightEntry>& highlights, const char* bookTitle,
          bool updateVault = true);
void rebuildVault();

// If a power cut left only all.md.bak, put all.md back. No-op when the live
// vault is already present and readable.
void recoverVault();

}  // namespace HighlightFile
