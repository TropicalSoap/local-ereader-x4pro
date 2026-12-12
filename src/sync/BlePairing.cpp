#include "BlePairing.h"

#ifdef FREEINK_BLE_SYNC

#include <BLEDevice.h>
#include <BLESecurity.h>
#include <BLEServer.h>
#include <BleSyncProtocol.h>
#include <Logging.h>
#include <esp32-hal.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <host/ble_gap.h>
#include <host/ble_hs.h>
#include <host/ble_store.h>

#include <atomic>

#include "BleSyncSession.h"
#include "SyncSessionPolicy.h"

namespace BlePairing {
namespace {

namespace P = BleSyncProtocol;

// User has this long to press Confirm; the SMP timeout is 30 s.
constexpr uint32_t kConfirmWaitMs = 25000;

std::atomic<State> gState{State::Idle};
std::atomic<uint32_t> gCode{0};
std::atomic<int> gAnswer{-1};  // -1 pending, 0 no, 1 yes
std::atomic<bool> gTaskRunning{false};
std::atomic<bool> gStopAdv{false};                     // set on the host task, done in tick()
std::atomic<uint16_t> gConn{BLE_HS_CONN_HANDLE_NONE};  // the phone's link, if one is up
bool gUp = false;

uint32_t gStartedAt = 0;

class Callbacks final : public BLESecurityCallbacks {
 public:
  uint32_t onPassKeyRequest() override { return 0; }
  void onPassKeyNotify(uint32_t) override {}
  bool onSecurityRequest() override { return true; }
  // Runs on the NimBLE host task; blocks it until the user answers.
  bool onConfirmPIN(uint32_t pin) override {
    gAnswer.store(-1);
    gCode.store(pin);
    gState.store(State::Confirm);
    LOG_INF("BLEPAIR", "numeric compare shown");
    const uint32_t t0 = millis();
    while (gAnswer.load() < 0 && millis() - t0 < kConfirmWaitMs) vTaskDelay(pdMS_TO_TICKS(50));
    const bool yes = gAnswer.load() == 1;
    LOG_INF("BLEPAIR", "compare yes=%d waited=%u", yes ? 1 : 0, static_cast<unsigned>(millis() - t0));
    if (!yes) gState.store(State::Failed);
    return yes;
  }
  void onAuthenticationComplete(ble_gap_conn_desc* desc) override {
    const bool ok =
        desc != nullptr && desc->sec_state.encrypted && desc->sec_state.authenticated && desc->sec_state.bonded;
    if (desc != nullptr) {
      LOG_INF("BLEPAIR", "auth enc=%d auth=%d bond=%d", desc->sec_state.encrypted ? 1 : 0,
              desc->sec_state.authenticated ? 1 : 0, desc->sec_state.bonded ? 1 : 0);
    }
    LOG_INF("BLEPAIR", "pairing %s", ok ? "done (bonded)" : "failed");
    gState.store(ok ? State::Paired : State::Failed);
    // Runs on the NimBLE host task: only flag it; tick() on the main loop stops advertising.
    if (ok) gStopAdv.store(true);
  }
};

Callbacks gCallbacks;

// Remembers the phone's link so stop() can close it before the stack goes down.
int onGap(ble_gap_event* event, void*) {
  if (event->type == BLE_GAP_EVENT_CONNECT && event->connect.status == 0) {
    gConn.store(event->connect.conn_handle);
  } else if (event->type == BLE_GAP_EVENT_DISCONNECT) {
    uint16_t h = event->disconnect.conn.conn_handle;
    gConn.compare_exchange_strong(h, BLE_HS_CONN_HANDLE_NONE);
  }
  return 0;
}

// Ends the phone's link and waits (feeding the 5 s loop watchdog) until it is
// gone, so BLEDevice::deinit never stops the host with a live connection.
void dropLink() {
  const uint16_t h = gConn.load();
  if (h == BLE_HS_CONN_HANDLE_NONE) return;
  if (ble_gap_conn_find(h, nullptr) == 0) {
    const int rc = ble_gap_terminate(h, 0x13);  // remote user terminated connection
    LOG_INF("BLEPAIR", "closing phone link rc=%d", rc);
    const uint32_t t0 = millis();
    while (ble_gap_conn_find(h, nullptr) == 0 && millis() - t0 < 3000) {
      delay(20);
      feedLoopWDT();
    }
  }
  gConn.store(BLE_HS_CONN_HANDLE_NONE);
}

bool bringUp() {
  if (gUp) return true;
  if (!BleSyncSession::radioAvailable() || !BLEDevice::init(P::kDeviceName)) return false;
  BLEDevice::setSecurityCallbacks(&gCallbacks);
  BLEDevice::setCustomGapHandler(onGap);
  BLESecurity::setAuthenticationMode(true, true, true);  // bond, MITM, LE Secure Connections
  BLESecurity::setCapability(ESP_IO_CAP_IO);             // display + yes/no: numeric compare
  gUp = true;
  return true;
}

void findTask(void*) {
  BLEScan* scan = BLEDevice::getScan();
  scan->setActiveScan(true);
  BLEScanResults* results = scan->start(4, false);
  const BLEUUID service(P::kServiceUuid);
  bool started = false;
  for (int i = 0; results != nullptr && i < results->getCount() && !started; ++i) {
    BLEAdvertisedDevice d = results->getDevice(i);
    if (!d.haveServiceUUID() || !d.isAdvertisingService(service)) continue;
    started = true;
    BLEClient* client = BLEDevice::createClient();
    if (client->connectTimeout(&d, 3000)) {
      client->secureConnection();  // numeric compare through onConfirmPIN
      client->disconnect();
    }
  }
  scan->clearResults();
  if (!started) LOG_INF("BLEPAIR", "no phone advertising the sync service");
  State expected = State::Searching;
  gState.compare_exchange_strong(expected, State::Advertising);
  if (gState.load() == State::Advertising) BLEDevice::startAdvertising();
  gTaskRunning.store(false);
  vTaskDelete(nullptr);
}

}  // namespace

State start() {
  if (!BleSyncSession::radioAvailable()) {
    gState.store(State::NeedsRestart);
    return gState.load();
  }
  if (!bringUp()) {
    gState.store(State::Failed);
    return gState.load();
  }
  BLEServer* server = BLEDevice::createServer();
  // No GATT service here on purpose: the Arduino BLE lib never frees a
  // server's services or characteristics (BLEServer has no destructor and
  // ~BLEService is private), which leaked ~1 KB per pair-mode run in the
  // middle of the heap. Pairing is GAP/SMP only, started by the phone's
  // createBond, so the server is only here for its connection callbacks.
  (void)server;
  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(P::kServiceUuid);
  adv->setScanResponse(true);  // name goes in the scan response
  BLEDevice::startAdvertising();
  gStartedAt = millis();
  gAnswer.store(-1);
  gStopAdv.store(false);
  gState.store(State::Advertising);
  LOG_INF("BLEPAIR", "pair mode on for %u s", static_cast<unsigned>(kPairWindowMs / 1000));
  return gState.load();
}

void findPhone() {
  if (!gUp || gTaskRunning.load() || gState.load() != State::Advertising) return;
  BLEDevice::getAdvertising()->stop();
  gState.store(State::Searching);
  gTaskRunning.store(true);
  if (xTaskCreatePinnedToCore(findTask, "blepair", 8192, nullptr, 1, nullptr, 0) != pdPASS) {
    gTaskRunning.store(false);
    gState.store(State::Advertising);
    BLEDevice::startAdvertising();
  }
}

State state() { return gState.load(); }
uint32_t code() { return gCode.load(); }
void answer(bool accept) { gAnswer.store(accept ? 1 : 0); }

void tick() {
  if (gStopAdv.exchange(false) && gUp) BLEDevice::getAdvertising()->stop();
  const State s = gState.load();
  if ((s == State::Advertising || s == State::Searching) &&
      SyncSessionPolicy::windowOver(gStartedAt, millis(), kPairWindowMs)) {
    if (s == State::Advertising) BLEDevice::getAdvertising()->stop();
    gState.store(State::TimedOut);
  }
}

void stop() {
  answer(false);
  const uint32_t t0 = millis();
  while (gTaskRunning.load() && millis() - t0 < 10000) {
    delay(20);
    feedLoopWDT();  // loop task watchdog is 5 s
  }
  if (gUp) {
    gStopAdv.store(false);
    BLEDevice::getAdvertising()->stop();
    feedLoopWDT();
    dropLink();
    LOG_INF("BLEPAIR", "radio off");
    BLEDevice::deinit(false);
    feedLoopWDT();
    gUp = false;
  }
  if (gState.load() != State::NeedsRestart) gState.store(State::Idle);
}

int forgetAll() {
  if (!bringUp()) return -1;
  int n = 0;
  ble_store_util_count(BLE_STORE_OBJ_TYPE_PEER_SEC, &n);
  const int rc = ble_store_clear();
  LOG_INF("BLEPAIR", "forgot %d bonds rc=%d", n, rc);
  BLEDevice::deinit(false);
  gUp = false;
  return rc == 0 ? n : -1;
}

}  // namespace BlePairing

#endif
