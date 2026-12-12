#pragma once

#include <stdint.h>

#include "WString.h"

class Preferences {
 public:
  bool begin(const char*, bool = false) { return true; }
  void end() {}
  bool putString(const char*, const char*) { return true; }
  String getString(const char*, const char* fallback = "") { return String(fallback); }
  bool putUInt(const char*, uint32_t) { return true; }
  uint32_t getUInt(const char*, uint32_t fallback = 0) { return fallback; }
  bool putBool(const char*, bool) { return true; }
  bool getBool(const char*, bool fallback = false) { return fallback; }
  bool clear() { return true; }
};
