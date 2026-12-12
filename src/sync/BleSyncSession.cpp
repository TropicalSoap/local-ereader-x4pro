#include "BleSyncSession.h"

#ifdef FREEINK_BLE_SYNC

#include <BLEDevice.h>
#include <BLESecurity.h>
#include <BleSyncProtocol.h>
#include <Logging.h>
#include <WiFi.h>
#include <esp32-hal-bt.h>
#include <esp32-hal.h>
#include <esp_bt.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <host/ble_store.h>

#include <atomic>

#include "CrossPointSettings.h"
#include "SyncPrompt.h"
#include "SyncSessionPolicy.h"
#include "SyncSpotsSd.h"

namespace BleSyncSession {
namespace {

namespace P = BleSyncProtocol;

constexpr uint32_t kScanSeconds = 2;
constexpr uint32_t kConnectTimeoutMs = 3000;

std::atomic<Result> gResult{Result::NotRun};
std::atomic<bool> gPullReady{false};
uint8_t gSessions = 0;
SyncVault::Spot gPush;  // owned by the session while it runs
bool gHavePush = false;
SyncVault::Spot gPulled;  // written by the BLE task, read by poll() after gPullReady
bool gPulledPhoneAhead = false;
bool gForceScan = false;  // serial test hook only: scan even with no bond

uint32_t freeInternal() { return static_cast<uint32_t>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)); }

void logHeap(const char* stage) {
  LOG_DBG("BLESYNC", "%s: free %u largest %u", stage, static_cast<unsigned>(freeInternal()),
          static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
}

bool haveBond() {
  int n = 0;
  return ble_store_util_count(BLE_STORE_OBJ_TYPE_PEER_SEC, &n) == 0 && n > 0;
}

bool writeJson(BLERemoteCharacteristic* c, const std::string& json, uint16_t mtu) {
  for (auto& f : P::frame(json, mtu)) {
    if (!c->writeValue(reinterpret_cast<uint8_t*>(f.data()), f.size(), true)) return false;
  }
  return true;
}

// Reads spot_result until one whole message is in (single frame normally).
bool readJson(BLERemoteCharacteristic* c, std::string& out) {
  P::Reassembler r;
  for (int i = 0; i < 255; ++i) {
    const String v = c->readValue();
    switch (r.add(std::string_view(v.c_str(), v.length()))) {
      case P::Reassembler::State::Done:
        out = r.message();
        return true;
      case P::Reassembler::State::Bad:
        return false;
      case P::Reassembler::State::NeedMore:
        break;
    }
  }
  return false;
}

Result exchange(bool pull) {
  if (!haveBond() && !gForceScan) return Result::NotSecure;  // the phone rejects unbonded peers; skip the scan
  BLEScan* scan = BLEDevice::getScan();
  scan->setActiveScan(true);
  feedLoopWDT();  // main-thread callers (before sleep, serial test): the loop watchdog is 5 s
  BLEScanResults* results = scan->start(kScanSeconds, false);
  feedLoopWDT();
  const BLEUUID service(P::kServiceUuid);
  int found = -1;
  for (int i = 0; results != nullptr && i < results->getCount(); ++i) {
    BLEAdvertisedDevice d = results->getDevice(i);
    if (d.haveServiceUUID() && d.isAdvertisingService(service)) {
      found = i;
      break;
    }
  }
  if (found < 0) {
    scan->clearResults();
    return Result::NoPhone;
  }
  BLEAdvertisedDevice phone = results->getDevice(found);
  scan->clearResults();

  BLEClient* client = BLEDevice::createClient();
  Result r = Result::Failed;
  if (client->connectTimeout(&phone, kConnectTimeoutMs)) {
    feedLoopWDT();
    client->setMTU(P::kMinMtu);
    const uint16_t mtu = client->getMTU();
    const bool secure = client->secureConnection();  // bonded link: re-encrypts, no code needed
    feedLoopWDT();
    if (!secure) {
      r = Result::NotSecure;
    } else if (BLERemoteService* svc = client->getService(service)) {
      BLERemoteCharacteristic* push = svc->getCharacteristic(P::kSpotPushUuid);
      BLERemoteCharacteristic* query = svc->getCharacteristic(P::kSpotQueryUuid);
      BLERemoteCharacteristic* result = svc->getCharacteristic(P::kSpotResultUuid);
      r = Result::Done;
      std::string json;
      if (gHavePush && push != nullptr && P::spotToJson(gPush, json) && !writeJson(push, json, mtu)) {
        r = Result::Failed;
      }
      if (pull && gHavePush && query != nullptr && result != nullptr && writeJson(query, P::queryJson(gPush.id), mtu) &&
          readJson(result, json)) {
        const P::Result res = P::parseResult(json);
        if (SyncSessionPolicy::acceptPulled(res, gPush.id)) {
          gPulled = res.spot;
          gPulledPhoneAhead = res.phoneAhead;
          gPullReady.store(true, std::memory_order_release);
        }
      }
      LOG_INF("BLESYNC", "mtu %u, push %d", static_cast<unsigned>(mtu), gHavePush ? 1 : 0);
    } else {
      r = Result::NoService;
    }
    client->disconnect();
  } else {
    r = Result::NoPhone;
  }
  return r;
}

std::atomic<bool> gSynced{false};
std::atomic<uint32_t> gSyncedAt{0};

Result runSession(bool pull, uint32_t* msOut = nullptr) {
  const int64_t t0 = esp_timer_get_time();
  if (!radioAvailable()) return Result::Failed;
  logHeap("before");
  if (!BLEDevice::init(P::kDeviceName)) return Result::Failed;
  BLESecurity::setAuthenticationMode(true, true, true);  // bond, MITM, LE Secure Connections
  BLESecurity::setCapability(ESP_IO_CAP_IO);
  logHeap("on");
  const Result r = exchange(pull);
  feedLoopWDT();
  BLEDevice::deinit(false);
  feedLoopWDT();
  logHeap("off");
  const auto ms = static_cast<uint32_t>((esp_timer_get_time() - t0) / 1000);
  if (msOut != nullptr) *msOut = ms;
  if (r == Result::Done) {
    gSyncedAt.store(millis());
    gSynced.store(true);
  }
  LOG_INF("BLESYNC", "session pull=%d result=%d in %u ms", pull ? 1 : 0, static_cast<int>(r),
          static_cast<unsigned>(ms));
  return r;
}

void wakeTask(void*) {
  gResult.store(runSession(true));
  vTaskDelete(nullptr);
}

bool allowed() {
  return SyncSessionPolicy::sessionAllowed(SETTINGS.bleSync != 0, radioAvailable(), WiFi.getMode() == WIFI_MODE_NULL,
                                           gResult.load() == Result::Running, gSessions);
}

}  // namespace

void releaseMemoryIfOff() {
  if (SETTINGS.bleSync || btMemReleased(BT_MODE_BLE)) return;
  // Controller is idle at boot (never started), which esp_bt_mem_release needs.
  if (esp_bt_mem_release(ESP_BT_MODE_BTDM) == ESP_OK) {
    btMarkMemReleased(BT_MODE_BLE);
    LOG_INF("BLESYNC", "sync off: Bluetooth memory returned to the heap");
  }
}

bool radioAvailable() { return !btMemReleased(BT_MODE_BLE); }

void startWakeSession() {
  if (!allowed() || gSessions > 0) return;
  std::string device;
  gHavePush = SyncSpotsSd::loadLatestOwn(gPush, device);  // SD read on the main thread
  if (!gHavePush) return;                                 // nothing to push or ask about yet
  ++gSessions;
  gResult.store(Result::Running);
  // NimBLE's host runs on core 0; keep this off the loop core and below it.
  if (xTaskCreatePinnedToCore(wakeTask, "blesync", 8192, nullptr, 1, nullptr, 0) != pdPASS) {
    gResult.store(Result::Failed);
  }
}

void pushBeforeSleep() {
  if (!SETTINGS.bleSync) return;
  if (gResult.load() == Result::Running) return;  // wake session still going; skip, the phone gets it next wake
  SyncSpotsSd::flush();
  if (!allowed()) return;
  std::string device;
  gHavePush = SyncSpotsSd::loadLatestOwn(gPush, device);
  if (!gHavePush) return;
  ++gSessions;
  gResult.store(runSession(false));
}

void poll() {
  if (!gPullReady.load(std::memory_order_acquire) || gResult.load() == Result::Running) return;
  gPullReady.store(false);
  const auto m = SyncSpotsSd::applyRemote(gPulled);
  LOG_INF("BLESYNC", "phone spot pct=%.4f phoneAhead=%d %s", gPulled.pct, gPulledPhoneAhead ? 1 : 0,
          m == SyncVault::Merge::TakeRemote ? "is further (saved)" : "not further (ignored)");
}

Result lastResult() { return gResult.load(); }

std::string syncedAgo() { return SyncPrompt::syncedAgo(gSynced.load(), gSyncedAt.load(), millis()); }

Result debugSession(bool pull, bool forceScan, uint32_t& ms, uint32_t& freeAfter) {
  ms = 0;
  gForceScan = forceScan;
  if (gResult.load() == Result::Running) return Result::Running;
  std::string device;
  gHavePush = SyncSpotsSd::loadLatestOwn(gPush, device);
  const Result r = runSession(pull, &ms);
  gForceScan = false;
  freeAfter = freeInternal();
  return r;
}

}  // namespace BleSyncSession

#endif
