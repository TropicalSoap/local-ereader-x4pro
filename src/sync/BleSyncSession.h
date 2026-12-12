#pragma once

// Reader side of the Bluetooth spot sync (docs/SYNC_PLAN.md, 2026-12-05).
// The reader is the BLE central; the phone is the GATT server. At most two
// short sessions per boot: one in the background right after wake (push the
// last own spot, pull the phone's spot for it) and one before sleep (push).
// Each session ends with a full stack shutdown (BLEDevice::deinit(false));
// the static BT memory is not released so the before-sleep push can still run.
//
// Received spots are only buffered in RAM by the BLE task. poll() commits them
// to the vault from the main loop after Bluetooth is off.
#ifdef FREEINK_BLE_SYNC

#include <SyncVault.h>

#include <cstdint>
#include <string>

namespace BleSyncSession {

enum class Result : uint8_t { NotRun, Running, NoPhone, NotSecure, NoService, Done, Failed };

// Boot: with the setting off, hands the ~24 KB of static Bluetooth memory to
// the heap (as a non-BLE build does). Bluetooth then needs a restart.
void releaseMemoryIfOff();
// False once the Bluetooth memory went back to the heap this boot.
bool radioAvailable();

// Non-blocking. No-op if the setting is off, Wi-Fi is on, or a session ran.
void startWakeSession();
// Blocking, bounded (about 6 s worst case). No-op if the setting is off.
void pushBeforeSleep();
// Main loop: commits a finished wake pull to the vault. Cheap when idle.
void poll();
Result lastResult();
// "Synced 5m ago" for the last good session this boot; empty if none.
std::string syncedAgo();

// Serial test hook (CMD:BLESYNC_SESSION): one blocking session now, ignoring
// the two-per-boot cap. forceScan scans even with no bonded phone (to time
// the no-phone path). Logs time and heap after teardown.
Result debugSession(bool pull, bool forceScan, uint32_t& ms, uint32_t& freeAfter);

}  // namespace BleSyncSession

#endif
