#include "BookPathSync.h"

#include <HalStorage.h>
#include <Logging.h>

#include <vector>

#include "BookStatusSd.h"
#include "BookmarkEntry.h"
#include "BookmarkFile.h"
#include "BookmarkUtil.h"
#include "CrossPointState.h"
#include "HighlightEntry.h"
#include "HighlightFile.h"
#include "HighlightUtil.h"
#include "ReadingLog.h"
#include "RecentBooksStore.h"

namespace {
void removeWithBackup(const std::string& path) {
  Storage.remove(path.c_str());
  Storage.remove((path + ".bak").c_str());
}
}  // namespace

void remapBookPath(const std::string& oldPath, const std::string& newPath, const std::string& oldCachePath,
                   const std::string& newCachePath) {
  if (oldPath.empty() || newPath.empty() || oldPath == newPath) return;

  std::vector<HighlightEntry> highlights;
  if (HighlightFile::load(oldPath, highlights) && !highlights.empty()) {
    if (HighlightFile::save(newPath, highlights, nullptr, /*updateVault=*/false)) {
      removeWithBackup(HighlightUtil::getCanonicalPath(oldPath));
      removeWithBackup(HighlightUtil::getLegacyCanonicalPath(oldPath));
      Storage.remove(HighlightUtil::getSidecarJsonPath(oldPath).c_str());
      Storage.remove(HighlightUtil::getSidecarMarkdownPath(oldPath).c_str());
      HighlightFile::rebuildVault();
    }
  }

  std::vector<BookmarkEntry> bookmarks;
  if (BookmarkFile::load(oldPath, bookmarks) && !bookmarks.empty()) {
    if (BookmarkFile::save(newPath, bookmarks)) {
      removeWithBackup(BookmarkUtil::getBookmarkPath(oldPath));
    }
  }

  READING_LOG.remapPath(oldPath.c_str(), newPath.c_str());
  BookStatusSd::noteMove(oldPath, newPath);
  RECENT_BOOKS.updatePath(oldPath, newPath, oldCachePath, newCachePath);
  if (APP_STATE.openEpubPath == oldPath) {
    APP_STATE.openEpubPath = newPath;
    APP_STATE.saveToFile();
  }
}
