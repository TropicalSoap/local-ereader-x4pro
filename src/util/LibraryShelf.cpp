#include "LibraryShelf.h"

#include <HalStorage.h>
#include <LibraryBuilder.h>
#include <Logging.h>

#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "BookMove.h"
#include "HighlightEntry.h"
#include "HighlightFile.h"
#include "TaskWatchdog.h"

namespace {
constexpr int kMaxDepth = 6;
constexpr int kMaxEntries = 400;
constexpr size_t kNameCap = 256;
constexpr const char* kBooks = "/Books";

std::string joinPath(const std::string& dir, const char* name) {
  if (dir == "/") return std::string("/") + name;
  return dir + "/" + name;
}

void rememberBooks(const std::string& dir, std::vector<std::string>& taken) {
  auto folder = Storage.open(dir.c_str());
  if (!folder || !folder.isDirectory()) return;
  folder.rewindDirectory();
  char name[kNameCap];
  for (auto file = folder.openNextFile(); file; file = folder.openNextFile()) {
    file.getName(name, sizeof(name));
    if (!file.isDirectory() && name[0] != '\0') taken.emplace_back(name);
    file.close();
  }
  folder.close();
}

void shelfRootBooks() {
  auto root = Storage.open("/");
  if (!root || !root.isDirectory()) return;
  root.rewindDirectory();

  struct Move {
    std::string from;
    std::string name;
  };
  std::vector<Move> pending;
  char name[kNameCap];
  for (auto file = root.openNextFile(); file; file = root.openNextFile()) {
    file.getName(name, sizeof(name));
    const bool isDir = file.isDirectory();
    file.close();
    if (isDir || name[0] == '\0' || name[0] == '.') continue;
    if (!isLooseBookName(name)) continue;
    pending.push_back({std::string("/") + name, name});
  }
  root.close();

  if (pending.empty()) return;

  Storage.mkdir(kBooks);
  std::vector<std::string> taken;
  rememberBooks(kBooks, taken);

  bool shelved = false;
  for (const auto& move : pending) {
    resetTaskWatchdogIfSubscribed();
    const std::string destName = shelfFileName(move.name, taken);
    const std::string dest = std::string(kBooks) + "/" + destName;
    if (Storage.exists(dest.c_str())) continue;
    // Journaled: a power cut between the book and cache renames is finished
    // on the next boot (BookMove::recoverOnBoot) instead of losing the cache.
    if (!BookMove::move({move.from, dest, shelfCacheDir(move.from), shelfCacheDir(dest)})) {
      LOG_ERR("LIB", "Shelf rename failed %s -> %s", move.from.c_str(), dest.c_str());
      continue;
    }
    shelved = true;
    taken.push_back(destName);
    LOG_INF("LIB", "Shelved %s -> %s", move.from.c_str(), dest.c_str());
  }
  // The index built on the way to the shelf still names the root path.
  // Mark it dirty so the next shelf load rebuilds instead of dropping the book.
  if (shelved) library::markLibraryIndexDirty();
}

std::string findMatchingBook(const std::string& dir, const std::string& stem) {
  static constexpr const char* kExts[] = {".epub", ".xtc", ".xtch", ".txt", ".md"};
  for (const char* ext : kExts) {
    const std::string book = joinPath(dir, (stem + ext).c_str());
    if (Storage.exists(book.c_str())) return book;
  }
  return {};
}

bool importJsonSidecarToBook(const std::string& sidecarPath, const std::string& bookPath) {
  std::vector<HighlightEntry> imported;
  if (!HighlightFile::loadSidecar(sidecarPath, imported)) return false;
  if (imported.empty()) return true;

  std::vector<HighlightEntry> existing;
  HighlightFile::load(bookPath, existing);
  bool added = false;
  for (const auto& entry : imported) {
    if (existing.size() >= HighlightFile::MAX_HIGHLIGHTS) break;
    const bool duplicate =
        std::any_of(existing.begin(), existing.end(), [&](const HighlightEntry& e) { return e.quote == entry.quote; });
    if (!duplicate) {
      existing.push_back(entry);
      added = true;
    }
  }
  if (!added) return true;
  return HighlightFile::save(bookPath, existing, nullptr);
}

bool sweepSidecars(const std::string& dir, const int depth, int& seen) {
  if (depth > kMaxDepth || seen >= kMaxEntries) return false;
  auto folder = Storage.open(dir.c_str());
  if (!folder || !folder.isDirectory()) return true;
  folder.rewindDirectory();

  struct Entry {
    std::string name;
    bool isDir;
  };
  std::vector<Entry> entries;
  char name[kNameCap];
  bool finished = true;
  for (auto file = folder.openNextFile(); file; file = folder.openNextFile()) {
    resetTaskWatchdogIfSubscribed();
    file.getName(name, sizeof(name));
    const bool isDir = file.isDirectory();
    file.close();
    if (name[0] == '\0' || strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
    if (++seen > kMaxEntries) {
      finished = false;
      break;
    }
    entries.push_back({name, isDir});
  }
  folder.close();

  for (const auto& entry : entries) {
    const std::string path = joinPath(dir, entry.name.c_str());
    if (entry.isDir) {
      if (entry.name[0] == '.' || entry.name == "System Volume Information") continue;
      if (!sweepSidecars(path, depth + 1, seen)) finished = false;
      continue;
    }
    if (!isHighlightSidecarName(entry.name)) continue;
    const std::string stem = sidecarBookStem(entry.name);
    const bool json = shelfEndsWith(entry.name, ".highlights.json");
    std::string book = findMatchingBook(dir, stem);
    if (book.empty()) book = findMatchingBook("/Books", stem);
    if (book.empty()) book = findMatchingBook("/Read", stem);
    if (json) {
      if (book.empty() || !importJsonSidecarToBook(path, book)) {
        LOG_INF("LIB", "Keeping sidecar with no book yet %s", path.c_str());
        continue;
      }
    }
    if (!Storage.remove(path.c_str())) {
      LOG_ERR("LIB", "Failed to remove sidecar %s", path.c_str());
    }
  }
  return finished;
}
}  // namespace

void libraryShelfRootBooks() { shelfRootBooks(); }

bool librarySweepSidecars() {
  int seen = 0;
  const bool finished = sweepSidecars("/", 0, seen);
  if (!finished) LOG_INF("LIB", "Library tidy stopped after %d entries", seen);
  return finished;
}

bool libraryTidy() {
  libraryShelfRootBooks();
  return librarySweepSidecars();
}
