#pragma once

#include <MarkVault.h>

#include <string>
#include <vector>

#include "BookmarkEntry.h"
#include "HighlightEntry.h"

// SD side of lib/MarkVault: mirrors the reader's per-book highlights and
// bookmarks into /.crosspoint/sync/highlights.jsonl and bookmarks.jsonl
// (shared with the companion Android app). The per-book files stay the reader's own
// copy; the vault is written only when a list is saved (a highlight or
// bookmark added, edited or deleted) or, once per book per boot, when an
// opened book has marks the vault has never seen. Never on a page turn.
namespace MarkVaultSd {

void mirrorHighlights(const std::string& bookPath, const std::vector<HighlightEntry>& highlights,
                      MarkVault::Mode mode = MarkVault::Mode::Save);
void mirrorBookmarks(const std::string& bookPath, const std::vector<BookmarkEntry>& bookmarks,
                     MarkVault::Mode mode = MarkVault::Mode::Save);

// Book open: adds marks from the legacy per-book files the vault lacks, once
// per book per boot. Nothing is edited or deleted.
void migrateHighlightsOnOpen(const std::string& bookPath, const std::vector<HighlightEntry>& highlights);
void migrateBookmarksOnOpen(const std::string& bookPath, const std::vector<BookmarkEntry>& bookmarks);

}  // namespace MarkVaultSd
