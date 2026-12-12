#pragma once

#ifndef AURELIUS_HOST_SIM
#include <FrontlightManager.h>
#endif

// Thin firmware HAL over the SDK frontlight manager. It is inert on boards
// without a frontlight, so callers do not need board-specific conditionals.
class HalFrontlight {
 public:
  static HalFrontlight& getInstance() { return instance; }

  void begin(uint8_t brightness, uint8_t warmth, bool on);

#ifdef AURELIUS_HOST_SIM
  bool present() const { return true; }
  bool hasColorTemperature() const { return true; }
#else
  bool present() const { return manager.present(); }
  bool hasColorTemperature() const { return manager.hasColorTemperature(); }
#endif

  void setBrightness(uint8_t percent);
  void setWarmth(uint8_t warmPercent);
  void setOn(bool on);

  uint8_t brightness() const { return lastBrightness; }
#ifdef AURELIUS_HOST_SIM
  uint8_t warmth() const { return lastWarmth; }
#else
  uint8_t warmth() const { return manager.colorTemperature(); }
#endif
  bool isOn() const { return lit; }

 private:
  HalFrontlight() = default;

#ifndef AURELIUS_HOST_SIM
  FrontlightManager manager;
#endif
  // The SDK represents off as brightness 0. Keep the selected brightness so
  // toggling back on restores it.
  uint8_t lastBrightness = 60;
#ifdef AURELIUS_HOST_SIM
  uint8_t lastWarmth = 50;
#endif
  bool lit = false;

  static HalFrontlight instance;
};

#define Frontlight HalFrontlight::getInstance()
