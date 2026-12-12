#include "BootGuard.h"

#include <Logging.h>

#include "CrossPointState.h"

void BootGuard::noteOpening(const std::string& path, const bool countUnsettledReopen) {
  APP_STATE.mutateAndSave([&](CrossPointState& state) {
    if (path.empty()) return false;
    if (shouldCountUnsettledReopen(state.bootGuardInFlight, state.bootGuardBook == path, countUnsettledReopen)) {
      if (state.bootGuardStrikes < 255) {
        state.bootGuardStrikes++;
        LOG_INF("BOOT", "Unsettled reopen of %s strikes=%u", path.c_str(), state.bootGuardStrikes);
      }
    } else if (openingSwitchesBook(state.bootGuardBook, path)) {
      state.bootGuardBook = path;
      state.bootGuardStrikes = 0;
    }
    state.bootGuardInFlight = true;
    return true;
  });
}

void BootGuard::noteSettled(const std::string& path) {
  APP_STATE.mutateAndSave([&](CrossPointState& state) {
    if (!settleMatchesOpen(path, state.bootGuardBook)) return false;
    state.bootGuardInFlight = false;
    state.bootGuardStrikes = 0;
    state.bootGuardBook.clear();
    return true;
  });
}

void BootGuard::noteCrashBoot() {
  std::string logged;
  uint8_t strikes = 0;
  APP_STATE.mutateAndSave([&](CrossPointState& state) {
    if (state.bootGuardBook.empty()) return false;
    if (state.bootGuardStrikes < 255) state.bootGuardStrikes++;
    state.bootGuardInFlight = false;
    logged = state.bootGuardBook;
    strikes = state.bootGuardStrikes;
    return true;
  });
  if (!logged.empty()) {
    LOG_INF("BOOT", "Crash boot for %s strikes=%u", logged.c_str(), strikes);
  }
}

bool BootGuard::shouldSkipAutoOpen(const std::string& path) {
  return shouldSkipAutoOpenFor(APP_STATE.bootGuardBook, APP_STATE.bootGuardStrikes, path);
}

void BootGuard::markSkipped() {
  APP_STATE.mutateAndSave([](CrossPointState& state) {
    state.bootGuardShowSkip = true;
    state.bootGuardInFlight = false;
    return true;
  });
}

bool BootGuard::consumeSkippedMessage() {
  bool consumed = false;
  APP_STATE.mutateAndSave([&](CrossPointState& state) {
    if (!state.bootGuardShowSkip) return false;
    state.bootGuardShowSkip = false;
    consumed = true;
    return true;
  });
  return consumed;
}

uint8_t BootGuard::strikes() { return APP_STATE.bootGuardStrikes; }
