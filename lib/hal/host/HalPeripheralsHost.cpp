#ifdef AURELIUS_HOST_SIM

#include <HalClock.h>
#include <HalFrontlight.h>
#include <HalMemory.h>
#include <HalPowerManager.h>
#include <HalSystem.h>
#include <HalTiltSensor.h>
#include <Logging.h>

#include <cstdlib>
#include <cstring>
#include <ctime>

HalClock halClock;

void HalClock::begin() {
  _available = true;
  LOG_INF("CLK", "Host clock");
}

void HalClock::setTimezone(const char* posixTz) {
  setenv("TZ", posixTz && posixTz[0] ? posixTz : "UTC0", 1);
  tzset();
  _hasCachedTime = false;
}

bool HalClock::localTime(struct tm& out) const {
  if (!_available) return false;
  const time_t now = time(nullptr);
  return localtime_r(&now, &out) != nullptr;
}

bool HalClock::getTime(uint8_t& hour, uint8_t& minute) const {
  struct tm local{};
  if (!localTime(local)) return false;
  hour = static_cast<uint8_t>(local.tm_hour);
  minute = static_cast<uint8_t>(local.tm_min);
  return true;
}

bool HalClock::getDate(uint16_t& year, uint8_t& month, uint8_t& day, uint8_t) const {
  struct tm local{};
  if (!localTime(local)) return false;
  year = static_cast<uint16_t>(local.tm_year + 1900);
  month = static_cast<uint8_t>(local.tm_mon + 1);
  day = static_cast<uint8_t>(local.tm_mday);
  return year >= 2024 && year <= 2099;
}

bool HalClock::formatTime(char* buf, size_t bufSize, bool use12Hour) const {
  uint8_t hour = 0;
  uint8_t minute = 0;
  if (!buf || !getTime(hour, minute)) return false;
  if (use12Hour) {
    const char* suffix = hour >= 12 ? "PM" : "AM";
    uint8_t h12 = hour % 12;
    if (h12 == 0) h12 = 12;
    return snprintf(buf, bufSize, "%u:%02u %s", h12, minute, suffix) > 0;
  }
  return snprintf(buf, bufSize, "%02u:%02u", hour, minute) > 0;
}

bool HalClock::syncFromNTP() { return false; }

HalFrontlight HalFrontlight::instance;

void HalFrontlight::begin(uint8_t brightness, uint8_t warmth, bool on) {
  lastBrightness = brightness > 100 ? 100 : brightness;
  lastWarmth = warmth > 100 ? 100 : warmth;
  lit = on;
  LOG_INF("LIGHT", "Frontlight tracked only: %u%% warm=%u%% %s", lastBrightness, lastWarmth, lit ? "on" : "off");
}
void HalFrontlight::setBrightness(uint8_t percent) { lastBrightness = percent > 100 ? 100 : percent; }
void HalFrontlight::setWarmth(uint8_t warmPercent) { lastWarmth = warmPercent > 100 ? 100 : warmPercent; }
void HalFrontlight::setOn(bool on) { lit = on; }

HalPowerManager powerManager;

void HalPowerManager::begin() {
  modeMutex = xSemaphoreCreateMutex();
  const char* env = std::getenv("AURELIUS_SIM_BATTERY");
  _batteryCachedPercent = env ? std::atoi(env) : 82;
  if (_batteryCachedPercent < 0) _batteryCachedPercent = 0;
  if (_batteryCachedPercent > 100) _batteryCachedPercent = 100;
}

void HalPowerManager::setPowerSaving(bool) {}

void HalPowerManager::startDeepSleep(HalGPIO&) const { LOG_INF("PWR", "Deep sleep is not emulated"); }

uint16_t HalPowerManager::getBatteryPercentage() const {
  return static_cast<uint16_t>(_batteryCachedPercent < 0 ? 0 : _batteryCachedPercent);
}

HalPowerManager::Lock::Lock() { valid = true; }
HalPowerManager::Lock::~Lock() = default;

HalTiltSensor halTiltSensor;

void HalTiltSensor::begin() { _available = false; }
bool HalTiltSensor::wake() { return false; }
bool HalTiltSensor::deepSleep() { return false; }
void HalTiltSensor::update(uint8_t, uint8_t, bool) {}
bool HalTiltSensor::wasTiltedForward() { return false; }
bool HalTiltSensor::wasTiltedBack() { return false; }
bool HalTiltSensor::hadActivity() { return false; }
void HalTiltSensor::clearPendingEvents() {}

namespace HalSystem {
void begin() {}
void checkPanic() {}
void dumpCrashReport() {}
void clearPanic() {}
std::string getPanicInfo(bool) { return {}; }
bool isRebootFromPanic() { return false; }
}  // namespace HalSystem

namespace {
HalMemory::HeapStats hostHeap() { return {200000000, 256000000, 180000000, 64000000}; }
}  // namespace

HalMemory::HeapStats HalMemory::getDefaultHeap() { return hostHeap(); }
HalMemory::HeapStats HalMemory::getInternalHeap() { return hostHeap(); }
HalMemory::HeapStats HalMemory::getPsramHeap() { return {8000000, 8000000, 8000000, 8000000}; }

void HalMemory::PsramDeleter::operator()(uint8_t* buffer) const { std::free(buffer); }

HalMemory::PsramBuffer HalMemory::allocatePsram(size_t bytes) {
  if (bytes == 0) return {};
  return PsramBuffer(static_cast<uint8_t*>(std::malloc(bytes)));
}

#endif
