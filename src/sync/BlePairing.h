#pragma once

// One-time pairing with the phone (LE Secure Connections, numeric compare,
// bond kept in NVS by NimBLE). Kept apart from the sync session because the
// phone-side flow (Android CompanionDeviceManager) is not confirmed yet.
//
// Main path: the reader advertises for 60 s as a connectable peripheral and
// the phone starts pairing. Fallback: findPhone() makes the reader scan for
// the phone's sync service and start pairing itself.
#ifdef FREEINK_BLE_SYNC

#include <cstdint>

namespace BlePairing {

enum class State : uint8_t { Idle, Advertising, Searching, Confirm, Paired, Failed, TimedOut, NeedsRestart };

constexpr uint32_t kPairWindowMs = 60000;

// Starts pair mode. NeedsRestart if the Bluetooth memory was given back at boot.
State start();
// Fallback: reader starts pairing with a phone advertising the sync service.
void findPhone();
State state();
uint32_t code();  // 6-digit numeric-compare value while state() == Confirm
void answer(bool accept);
// Call from the activity loop: ends the window after kPairWindowMs.
void tick();
// Stops advertising and shuts the stack down. Safe to call twice.
void stop();
// Deletes every stored bond. Returns how many peers were stored, or -1.
int forgetAll();

}  // namespace BlePairing

#endif
