#pragma once

#include <cstdint>

// Bounds how long a blocked wait keeps feeding the loop-task watchdog.
//
// RenderLock and requestUpdateAndWait() wake every 500 ms and feed the watchdog
// so a long panel refresh does not trigger a reset. Without a cap, a real
// deadlock would keep feeding it forever and freeze the reader instead of
// rebooting it. After kDefaultCapMs of waiting the budget says stop feeding, so
// the watchdog fires and the reader restarts.
class WatchdogFeedBudget {
 public:
  static constexpr uint32_t kDefaultCapMs = 30000;

  explicit WatchdogFeedBudget(const uint32_t capMs = kDefaultCapMs) : capMs_(capMs) {}

  // Call after each wait slice that timed out. Returns true while the watchdog
  // may still be fed for this wait.
  bool mayFeedAfterSlice(const uint32_t sliceMs) {
    if (waitedMs_ <= capMs_) waitedMs_ += sliceMs;
    return waitedMs_ <= capMs_;
  }

  // True exactly once, the first time the cap is exceeded (for a single log line).
  bool justExceeded() {
    if (waitedMs_ > capMs_ && !reported_) {
      reported_ = true;
      return true;
    }
    return false;
  }

  uint32_t waitedMs() const { return waitedMs_; }

 private:
  uint32_t capMs_;
  uint32_t waitedMs_ = 0;
  bool reported_ = false;
};
