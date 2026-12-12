#include "BookStatusSd.h"

#include <Logging.h>

#include <mutex>

#include "GoalVaultSd.h"
#include "RecentBooksStore.h"

namespace BookStatusSd {
namespace {

std::mutex gMutex;
BookStatus::Store gStore;
bool gLoaded = false;

// Locked. First use: load the file; with none yet, seed it from the recent
// books so books already being read show up as Reading right away.
void ensureLoaded() {
  if (gLoaded) return;
  gLoaded = true;
  if (BookStatus::load(GoalVaultSd::fs(), gStore)) return;
  bool any = false;
  for (const auto& b : RECENT_BOOKS.getBooks()) any = gStore.noteClose(b.path, b.progressPercent) || any;
  if (any && !BookStatus::save(GoalVaultSd::fs(), gStore)) LOG_ERR("BKST", "seed save failed");
}

void saveLocked() {
  if (!BookStatus::save(GoalVaultSd::fs(), gStore)) LOG_ERR("BKST", "library_status.bin save failed");
}

}  // namespace

BookStatus::Status statusOf(const std::string& path) {
  std::lock_guard<std::mutex> lock(gMutex);
  ensureLoaded();
  return gStore.statusOf(path);
}

BookStatus::Store snapshot() {
  std::lock_guard<std::mutex> lock(gMutex);
  ensureLoaded();
  return gStore;
}

void noteClose(const std::string& path, const int percent, const bool finished) {
  std::lock_guard<std::mutex> lock(gMutex);
  ensureLoaded();
  if (gStore.noteClose(path, percent, finished)) saveLocked();
}

void noteMove(const std::string& from, const std::string& to) {
  std::lock_guard<std::mutex> lock(gMutex);
  ensureLoaded();
  if (gStore.noteMove(from, to)) saveLocked();
}

void noteRemove(const std::string& path) {
  std::lock_guard<std::mutex> lock(gMutex);
  ensureLoaded();
  if (gStore.noteRemove(path)) saveLocked();
}

}  // namespace BookStatusSd
