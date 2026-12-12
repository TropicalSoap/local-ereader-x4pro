#pragma once

// The small decisions of the Bluetooth sync session and pair mode, kept pure
// so the host tests cover them (src/sync runs them on the device).

#include <cstdint>
#include <cstdio>
#include <string_view>

#include "BleSyncProtocol.h"

namespace SyncSessionPolicy {

// Sessions per boot: one after wake (push + pull), one before sleep (push).
constexpr uint8_t kMaxSessionsPerBoot = 2;

// A session may start only with the setting on, the Bluetooth memory still
// held, Wi-Fi off, nothing running and the per-boot budget left.
inline bool sessionAllowed(bool settingOn, bool radioAvailable, bool wifiOff, bool running, uint8_t sessionsRun) {
  return settingOn && radioAvailable && wifiOff && !running && sessionsRun < kMaxSessionsPerBoot;
}

// A phone answer is used only when it is a whole "ok" result for the book asked about.
inline bool acceptPulled(const BleSyncProtocol::Result& res, std::string_view askedId) {
  return res.status == BleSyncProtocol::Result::Status::Ok && !askedId.empty() && res.spot.id == askedId;
}

// Pair mode closes after windowMs; unsigned math so a millis() wrap can't keep it open.
inline bool windowOver(uint32_t startedAtMs, uint32_t nowMs, uint32_t windowMs) {
  return static_cast<uint32_t>(nowMs - startedAtMs) >= windowMs;
}

// The numeric-compare code as both devices show it: six digits, leading zeros kept.
inline void formatCode(uint32_t code, char (&out)[8]) {
  std::snprintf(out, sizeof(out), "%06u", static_cast<unsigned>(code % 1000000u));
}

}  // namespace SyncSessionPolicy
