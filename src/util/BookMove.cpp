#include "BookMove.h"

#include <HalStorage.h>
#include <LibraryBuilder.h>
#include <Logging.h>

#include <cstdlib>
#include <string>

#include "BookPathSync.h"

#ifdef AURELIUS_HOST_SIM
#include <unistd.h>
#endif

namespace {

constexpr const char* kJournalPath = "/.crosspoint/book_move.txt";

bool writeJournal(const BookMovePlan::Journal& j) {
  const std::string text = BookMovePlan::encode(j);
  HalFile f;
  if (!Storage.openFileForWrite("MOV", kJournalPath, f)) return false;
  const size_t written = f.write(text.data(), text.size());
  const bool synced = written == text.size() && f.sync();
  f.close();
  return synced;
}

// Sim-only power-cut point for scripts/sim/powercut.py: with
// AURELIUS_SIM_CUT=book-move the simulator stops dead right after the book
// rename, before the cache rename. Compiled out of device firmware.
void simCutPoint(const char* name) {
#ifdef AURELIUS_HOST_SIM
  const char* cut = std::getenv("AURELIUS_SIM_CUT");
  if (cut && std::string(cut) == name) {
    LOG_INF("MOV", "Sim power cut at %s", name);
    _exit(0);
  }
#else
  (void)name;
#endif
}

void renameCache(const std::string& from, const std::string& to) {
  if (!Storage.rename(from.c_str(), to.c_str())) {
    LOG_ERR("MOV", "Failed to rename cache dir %s -> %s (non-fatal)", from.c_str(), to.c_str());
  }
}

struct StorageFs {
  static bool exists(const std::string& p) { return Storage.exists(p.c_str()); }
  static bool rename(const std::string& a, const std::string& b) { return Storage.rename(a.c_str(), b.c_str()); }
  static bool removeDir(const std::string& p) { return Storage.removeDir(p.c_str()); }
};

// Move the cache to its new name without deleting a cache already there until
// the new one is in place (see BookMovePlan::installCache).
void installCache(const std::string& from, const std::string& to) {
  StorageFs fs;
  if (!BookMovePlan::installCache(fs, from, to)) {
    LOG_ERR("MOV", "Failed to move cache dir %s -> %s (non-fatal, old cache kept)", from.c_str(), to.c_str());
  }
}

}  // namespace

namespace BookMove {

bool move(const BookMovePlan::Journal& j) {
  const bool hasCache = !j.oldCache.empty() && !j.newCache.empty() && Storage.exists(j.oldCache.c_str());
  BookMovePlan::Journal plan = j;
  if (!hasCache) {
    plan.oldCache.clear();
    plan.newCache.clear();
  }
  const bool journaled = writeJournal(plan);
  if (!journaled) LOG_ERR("MOV", "Could not write move journal; moving %s without it", j.src.c_str());

  if (!Storage.rename(j.src.c_str(), j.dst.c_str())) {
    LOG_ERR("MOV", "Failed to move %s -> %s", j.src.c_str(), j.dst.c_str());
    if (journaled) Storage.remove(kJournalPath);
    return false;
  }
  simCutPoint("book-move");
  if (hasCache) {
    installCache(j.oldCache, j.newCache);
  }
  remapBookPath(j.src, j.dst, plan.oldCache, plan.newCache);
  library::markLibraryIndexDirty();
  if (journaled) Storage.remove(kJournalPath);
  return true;
}

void recoverOnBoot() {
  if (!Storage.exists(kJournalPath)) return;
  const String text = Storage.readFile(kJournalPath);
  BookMovePlan::Journal j;
  if (!BookMovePlan::decode(std::string(text.c_str()), j)) {
    // Cut while the journal itself was being written: no rename had started.
    LOG_INF("MOV", "Dropping an incomplete move journal");
    Storage.remove(kJournalPath);
    return;
  }
  const bool hasCache = !j.oldCache.empty();
  BookMovePlan::CardState s;
  s.bookAtSrc = Storage.exists(j.src.c_str());
  s.bookAtDst = Storage.exists(j.dst.c_str());
  s.oldCacheThere = hasCache && Storage.exists(j.oldCache.c_str());
  s.newCacheThere = hasCache && Storage.exists(j.newCache.c_str());
  const BookMovePlan::Plan p = BookMovePlan::plan(s);
  if (p.bookMoved) {
    LOG_INF("MOV", "Finishing an interrupted move: %s -> %s", j.src.c_str(), j.dst.c_str());
    if (p.renameCacheForward) renameCache(j.oldCache, j.newCache);
    if (hasCache) {
      StorageFs fs;
      BookMovePlan::settleAsideCache(fs, j.newCache);
    }
    // Every step of remapBookPath is a no-op when it already ran.
    remapBookPath(j.src, j.dst, j.oldCache, j.newCache);
    // The library index may still name the old path.
    library::markLibraryIndexDirty();
  } else if (p.renameCacheBack) {
    LOG_INF("MOV", "Undoing a half-done move of %s", j.src.c_str());
    renameCache(j.newCache, j.oldCache);
  }
  Storage.remove(kJournalPath);
}

}  // namespace BookMove
