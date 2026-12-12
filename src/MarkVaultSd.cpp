#include "MarkVaultSd.h"

#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <ctime>

#include "GoalVaultSd.h"

namespace MarkVaultSd {
namespace {

// UTC seconds when the clock is set, else 0 (upd is only a hint; n decides).
uint64_t nowUpd() {
  const time_t t = time(nullptr);
  return t > 1609459200 ? static_cast<uint64_t>(t) : 0;
}

template <typename Entry, typename Fn>
void mirror(const MarkVault::Kind kind, const std::string& bookPath, const std::vector<Entry>& entries,
            const MarkVault::Mode mode, Fn toLine) {
  if (mode == MarkVault::Mode::Migrate && entries.empty()) return;
  if (!Storage.ensureDirectoryExists(GoalVault::kDir)) return;
  const std::string by = GoalVaultSd::deviceId();
  const std::string book = GoalVaultSd::docIdFor(bookPath);
  if (by.empty() || !GoalVault::isDocId(book)) return;  // unreadable book or meta: nothing written
  std::vector<MarkVault::MarkLine> lines;
  lines.reserve(entries.size());
  for (const auto& e : entries) lines.push_back(toLine(book, e));
  if (!MarkVault::saveOwn(GoalVaultSd::fs(), kind, book, lines, by, nowUpd(), mode)) {
    LOG_ERR("MVLT", "%s save failed", MarkVault::pathFor(kind));
  }
}

MarkVault::MarkLine highlightLine(const std::string& book, const HighlightEntry& h) {
  return MarkVault::fromHighlight(book, h.quote, h.percentage, h.computedSpineIndex, h.computedChapterProgress,
                                  h.computedChapterPageCount);
}

MarkVault::MarkLine bookmarkLine(const std::string& book, const BookmarkEntry& b) {
  return MarkVault::fromBookmark(book, b.name, b.summary, b.percentage, b.computedSpineIndex, b.computedChapterProgress,
                                 b.computedChapterPageCount);
}

}  // namespace

void mirrorHighlights(const std::string& bookPath, const std::vector<HighlightEntry>& highlights,
                      const MarkVault::Mode mode) {
  mirror(MarkVault::Kind::Highlight, bookPath, highlights, mode, highlightLine);
}

void mirrorBookmarks(const std::string& bookPath, const std::vector<BookmarkEntry>& bookmarks,
                     const MarkVault::Mode mode) {
  mirror(MarkVault::Kind::Bookmark, bookPath, bookmarks, mode, bookmarkLine);
}

namespace {
// True the first time a book is seen in this list this boot.
bool firstThisBoot(std::vector<std::string>& done, const std::string& bookPath) {
  if (std::find(done.begin(), done.end(), bookPath) != done.end()) return false;
  if (done.size() >= 32) done.clear();
  done.push_back(bookPath);
  return true;
}
}  // namespace

void migrateHighlightsOnOpen(const std::string& bookPath, const std::vector<HighlightEntry>& highlights) {
  static std::vector<std::string> done;
  if (highlights.empty() || !firstThisBoot(done, bookPath)) return;
  mirrorHighlights(bookPath, highlights, MarkVault::Mode::Migrate);
}

void migrateBookmarksOnOpen(const std::string& bookPath, const std::vector<BookmarkEntry>& bookmarks) {
  static std::vector<std::string> done;
  if (bookmarks.empty() || !firstThisBoot(done, bookPath)) return;
  mirrorBookmarks(bookPath, bookmarks, MarkVault::Mode::Migrate);
}

}  // namespace MarkVaultSd
