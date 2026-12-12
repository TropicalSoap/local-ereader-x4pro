#pragma once
#include <cstdint>
#include <string>

// Consecutive crash boots of the same book. Auto-open skips after LIMIT
// strikes and lands on Home. Manual open from Recents still works.
namespace BootGuard {
constexpr uint8_t LIMIT = 3;

// Pure decision helpers (host-tested). noteOpening() applies these to APP_STATE.
// A deliberate switch to a different book is not a crash-boot: it resets.
inline bool openingSwitchesBook(const std::string& currentBook, const std::string& path) { return currentBook != path; }

inline bool shouldCountUnsettledReopen(const bool inFlight, const bool sameBook, const bool countUnsettledReopen) {
  return inFlight && sameBook && countUnsettledReopen;
}

inline bool shouldSkipAutoOpenFor(const std::string& guardedBook, const uint8_t strikes, const std::string& path) {
  return !path.empty() && path == guardedBook && strikes >= LIMIT;
}

// A settle from the render task applies only to the book that is still opening.
// A newer noteOpening() changes the guarded path, and the stale settle must not
// clear it.
inline bool settleMatchesOpen(const std::string& settledPath, const std::string& guardedBook) {
  return !settledPath.empty() && settledPath == guardedBook;
}

void noteOpening(const std::string& path, bool countUnsettledReopen = false);
void noteSettled(const std::string& path);
void noteCrashBoot();
bool shouldSkipAutoOpen(const std::string& path);
void markSkipped();
bool consumeSkippedMessage();
uint8_t strikes();
}  // namespace BootGuard
