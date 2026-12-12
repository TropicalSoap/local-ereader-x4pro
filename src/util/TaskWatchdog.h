#pragma once

#if defined(ARDUINO)
#include <esp_err.h>
#include <esp_task_wdt.h>

inline void resetTaskWatchdogIfSubscribed() {
  if (esp_task_wdt_status(nullptr) == ESP_OK) {
    esp_task_wdt_reset();
  }
}
#else
inline unsigned& watchdogPetCount() {
  static unsigned count = 0;
  return count;
}

inline void resetTaskWatchdogIfSubscribed() { ++watchdogPetCount(); }
#endif
