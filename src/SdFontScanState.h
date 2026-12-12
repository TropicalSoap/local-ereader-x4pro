#pragma once

#include <atomic>

/// Which SD font scans are owed. Two different reasons, kept apart on purpose:
///
///  - changed:         the web UI uploaded or deleted a font, so the card differs from what the registry
///                     (and the font the reader has loaded) was built from. Re-scan AND reload.
///  - fullScanPending: boot only scanned the saved family; the rest of /.fonts + /fonts is not listed
///                     yet. A list (Settings, the web UI) must scan before it shows families. The
///                     font that is already loaded is fine, so opening a book neither scans nor reloads.
///
/// Thread-safe: the web server task marks `changed`.
class SdFontScanState {
 public:
  void markChanged() { changed_.store(true, std::memory_order_release); }
  void markFullScanPending() { fullScanPending_.store(true, std::memory_order_release); }

  /// A list is about to show families. True when a scan is owed; clears both reasons.
  bool takeForList() {
    const bool changed = changed_.exchange(false, std::memory_order_acquire);
    const bool pending = fullScanPending_.exchange(false, std::memory_order_acquire);
    return changed || pending;
  }

  struct ReaderPlan {
    bool rescan = false;   // run a full discover first
    bool changed = false;  // the card changed since the font was loaded: reload it
  };

  /// A book is opening. Scan only when the card changed or the wanted family is not known yet.
  /// A scan satisfies the pending full scan; skipping it leaves that for the next list.
  ReaderPlan takeForReader(const bool wantedFamilyKnown) {
    ReaderPlan plan;
    plan.changed = changed_.exchange(false, std::memory_order_acquire);
    plan.rescan = plan.changed || !wantedFamilyKnown;
    if (plan.rescan) fullScanPending_.store(false, std::memory_order_release);
    return plan;
  }

  bool fullScanPending() const { return fullScanPending_.load(std::memory_order_acquire); }
  bool changed() const { return changed_.load(std::memory_order_acquire); }

 private:
  std::atomic<bool> changed_{false};
  std::atomic<bool> fullScanPending_{false};
};
