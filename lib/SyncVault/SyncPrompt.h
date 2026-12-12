#pragma once

// What the reader shows about Bluetooth sync: the "phone is ahead" check on
// book open and the "Synced Xm ago" line. Pure, so the host tests cover it.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

#include "SyncVault.h"

namespace SyncPrompt {

// The phone must be at least one whole percent further before the reader asks.
constexpr double kMinLead = 0.01;

// A spot another device wrote for this book that is further than here.
inline bool phoneAhead(const SyncVault::SpotTable& table, std::string_view docId, std::string_view ownDevice,
                       double localPct, SyncVault::Spot& out) {
  if (docId.empty()) return false;
  const SyncVault::Spot* s = table.find(docId);
  if (s == nullptr || s->by.empty() || s->by == ownDevice) return false;
  if (!(s->pct >= 0.0 && s->pct <= 1.0)) return false;
  if (!(s->pct >= localPct + kMinLead)) return false;
  out = *s;
  return true;
}

// Whole percent as the reader shows it: rounded, 0..100, and never 100 before the end.
inline int percentOf(double pct) {
  if (!(pct > 0.0)) return 0;
  if (pct >= 1.0) return 100;
  const int p = static_cast<int>(std::lround(pct * 100.0));
  return p >= 100 ? 99 : p;
}

// "Phone is at 42% — jump?"
inline std::string jumpQuestion(double pct) {
  char buf[40];
  std::snprintf(buf, sizeof(buf), "Phone is at %d%% \xE2\x80\x94 jump?", percentOf(pct));
  return buf;
}

// Page for a TXT/XTC spot: the phone's page when the page counts match, else by percent.
inline int plainPage(const SyncVault::Spot& spot, int pageCount) {
  if (pageCount <= 0) return 0;
  if (spot.pageCount == pageCount && spot.page >= 0 && spot.page < pageCount) return spot.page;
  const int p = static_cast<int>(std::lround(spot.pct * (pageCount - 1)));
  return p < 0 ? 0 : (p >= pageCount ? pageCount - 1 : p);
}

// "Synced just now" / "Synced 5m ago" / "Synced 2h ago" / "Synced 3d ago"; empty
// when this boot hasn't synced. Times are millis(); unsigned math survives a wrap.
inline std::string syncedAgo(bool synced, uint32_t syncedAtMs, uint32_t nowMs) {
  if (!synced) return {};
  const uint32_t s = static_cast<uint32_t>(nowMs - syncedAtMs) / 1000u;
  char buf[32];
  if (s < 60) return "Synced just now";
  if (s < 3600) {
    std::snprintf(buf, sizeof(buf), "Synced %um ago", static_cast<unsigned>(s / 60));
  } else if (s < 86400) {
    std::snprintf(buf, sizeof(buf), "Synced %uh ago", static_cast<unsigned>(s / 3600));
  } else {
    std::snprintf(buf, sizeof(buf), "Synced %ud ago", static_cast<unsigned>(s / 86400));
  }
  return buf;
}

// The line the reader's menu and toolbar show: only with Bluetooth Sync on and a
// good session this boot (ago is syncedAgo()); otherwise nothing, so no clutter.
inline std::string hudNote(bool settingOn, const std::string& ago) { return settingOn ? ago : std::string(); }

}  // namespace SyncPrompt
