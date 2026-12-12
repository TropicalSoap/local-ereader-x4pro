#include "RecentBooksStore.h"

#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Xtc.h>

#include <algorithm>
#include <iterator>
#include <mutex>

#include "RecentProgressPolicy.h"

void RecentBooksStore::toJson(JsonDocument& doc) const {
  JsonArray arr = doc["books"].to<JsonArray>();
  for (const auto& book : recentBooks) {
    JsonObject obj = arr.add<JsonObject>();
    obj["path"] = book.path;
    obj["title"] = book.title;
    obj["author"] = book.author;
    obj["coverBmpPath"] = book.coverBmpPath;
    obj["progress"] = book.progressPercent;
    book.serializedPercent = book.progressPercent;
  }
}

bool RecentBooksStore::saveLocked() const {
  JsonDocument doc;
  toJson(doc);
  const bool written = writeDocToFile(getFilePath(), doc);
  recentProgressAfterWrite(recentBooks, written);
  return written;
}

bool RecentBooksStore::saveToFile() const {
  std::lock_guard<std::mutex> lock(storeMutex);
  return saveLocked();
}

bool RecentBooksStore::fromJson(JsonVariantConst doc) {
  // Tolerate a missing/invalid 'books' key (treat as empty list); only a
  // JSON parse error is fatal. A null JsonArray iterates zero times.
  recentBooks.clear();
  JsonArrayConst arr = doc["books"].as<JsonArrayConst>();
  recentBooks.reserve(std::min(arr.size(), static_cast<size_t>(MAX_RECENT_BOOKS)));
  for (JsonObjectConst obj : arr) {
    if (getCount() >= MAX_RECENT_BOOKS) break;
    RecentBook book;
    book.path = obj["path"] | "";
    book.title = obj["title"] | "";
    book.author = obj["author"] | "";
    book.coverBmpPath = obj["coverBmpPath"] | "";
    book.progressPercent = obj["progress"] | 0;
    if (book.progressPercent < 0) book.progressPercent = 0;
    if (book.progressPercent > 100) book.progressPercent = 100;
    book.savedPercent = book.progressPercent;
    recentBooks.push_back(book);
  }

  LOG_DBG("RBS", "Recent books loaded from file (%d entries)", getCount());
  return true;
}

void RecentBooksStore::addBook(const std::string& path, const std::string& title, const std::string& author,
                               const std::string& coverBmpPath) {
  std::lock_guard<std::mutex> lock(storeMutex);
  // Drop stale entries first so a new add can't evict a valid book in their stead.
  const bool pruned = pruneMissing();
  if (!pruned && !recentBooks.empty() && recentBooks[0].path == path && recentBooks[0].title == title &&
      recentBooks[0].author == author && recentBooks[0].coverBmpPath == coverBmpPath) {
    return;
  }

  // Remove existing entry if present, keeping the percent already recorded.
  auto it =
      std::find_if(recentBooks.begin(), recentBooks.end(), [&](const RecentBook& book) { return book.path == path; });
  int keptPercent = 0;
  if (it != recentBooks.end()) {
    keptPercent = it->progressPercent;
    recentBooks.erase(it);
  }

  // Add to front
  RecentBook added{path, title, author, coverBmpPath};
  added.progressPercent = keptPercent;
  recentBooks.insert(recentBooks.begin(), std::move(added));

  // Trim to max size
  if (recentBooks.size() > MAX_RECENT_BOOKS) {
    recentBooks.resize(MAX_RECENT_BOOKS);
  }

  saveLocked();
}

void RecentBooksStore::setProgress(const std::string& path, int percent) {
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  std::lock_guard<std::mutex> lock(storeMutex);
  auto it =
      std::find_if(recentBooks.begin(), recentBooks.end(), [&](const RecentBook& book) { return book.path == path; });
  if (it == recentBooks.end() || it->progressPercent == percent) return;
  it->progressPercent = percent;
  if (recentProgressNeedsSaveNow(it->savedPercent, percent)) saveLocked();
}

void RecentBooksStore::flushProgress() {
  std::lock_guard<std::mutex> lock(storeMutex);
  const bool changed = std::any_of(recentBooks.begin(), recentBooks.end(),
                                   [](const RecentBook& book) { return book.progressPercent != book.savedPercent; });
  if (changed) saveLocked();
}

void RecentBooksStore::updateBook(const std::string& path, const std::string& title, const std::string& author,
                                  const std::string& coverBmpPath) {
  std::lock_guard<std::mutex> lock(storeMutex);
  auto it =
      std::find_if(recentBooks.begin(), recentBooks.end(), [&](const RecentBook& book) { return book.path == path; });
  if (it != recentBooks.end()) {
    RecentBook& book = *it;
    book.title = title;
    book.author = author;
    book.coverBmpPath = coverBmpPath;
    saveLocked();
  }
}

bool RecentBooksStore::removeByPath(const std::string& path) {
  std::lock_guard<std::mutex> lock(storeMutex);
  auto it =
      std::find_if(recentBooks.begin(), recentBooks.end(), [&](const RecentBook& book) { return book.path == path; });
  if (it == recentBooks.end()) {
    return false;
  }
  recentBooks.erase(it);
  if (!saveLocked()) {
    LOG_ERR("RBS", "Failed to persist removal of recent book: %s", path.c_str());
  }
  return true;
}

void RecentBooksStore::updatePath(const std::string& oldPath, const std::string& newPath,
                                  const std::string& oldCachePath, const std::string& newCachePath) {
  std::lock_guard<std::mutex> lock(storeMutex);
  auto it = std::find_if(recentBooks.begin(), recentBooks.end(),
                         [&](const RecentBook& book) { return book.path == oldPath; });
  if (it == recentBooks.end()) {
    return;
  }
  it->path = newPath;
  if (!oldCachePath.empty() && !it->coverBmpPath.empty() && it->coverBmpPath.rfind(oldCachePath, 0) == 0) {
    it->coverBmpPath = newCachePath + it->coverBmpPath.substr(oldCachePath.size());
  }
  saveLocked();
}

bool RecentBooksStore::isMissing(const RecentBook& book) { return !Storage.exists(book.path.c_str()); }

bool RecentBooksStore::pruneMissing() {
  const size_t before = recentBooks.size();
  recentBooks.erase(std::remove_if(recentBooks.begin(), recentBooks.end(), &isMissing), recentBooks.end());
  return recentBooks.size() != before;
}

RecentBook RecentBooksStore::getDataFromBook(std::string path) const {
  std::string lastBookFileName = "";
  const size_t lastSlash = path.find_last_of('/');
  if (lastSlash != std::string::npos) {
    lastBookFileName = path.substr(lastSlash + 1);
  }

  LOG_DBG("RBS", "Loading recent book: %s", path.c_str());

  // If epub, try to load the metadata for title/author and cover.
  // Use buildIfMissing=false to avoid heavy epub loading on boot; getTitle()/getAuthor() may be
  // blank until the book is opened, and entries with missing title are omitted from recent list.
  if (FsHelpers::hasEpubExtension(lastBookFileName)) {
    auto epub = makeUniqueNoThrow<Epub>(path, "/.crosspoint");
    if (!epub) {
      LOG_ERR("RBS", "OOM: Epub metadata");
      return RecentBook{path, "", "", ""};
    }
    epub->load(false, true);
    return RecentBook{path, epub->getTitle(), epub->getAuthor(), epub->getThumbBmpPath()};
  } else if (FsHelpers::hasXtcExtension(lastBookFileName)) {
    // Handle XTC file
    auto xtc = makeUniqueNoThrow<Xtc>(path, "/.crosspoint");
    if (!xtc) {
      LOG_ERR("RBS", "OOM: Xtc metadata");
      return RecentBook{path, "", "", ""};
    }
    if (xtc->load()) {
      return RecentBook{path, xtc->getTitle(), xtc->getAuthor(), xtc->getThumbBmpPath()};
    }
  } else if (FsHelpers::hasTxtExtension(lastBookFileName) || FsHelpers::hasMarkdownExtension(lastBookFileName)) {
    return RecentBook{path, lastBookFileName, "", ""};
  }
  return RecentBook{path, "", "", ""};
}
