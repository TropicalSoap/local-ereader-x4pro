#pragma once

#include <stdint.h>

// Host stand-in for the FreeInk board profile. The X4 Pro panel is a
// UC8179. This stub does not carry the SDK's SSD1677 default or the 0x1C
// FAST-DU shortcut.
namespace BoardConfig {

enum class DisplayController : uint8_t {
  SSD1677,
  UC8253,
  ED2208,
  LgfxEpd,
  IT8951,
  UC8279,
  UC8179,
  UC8279C,
};

enum class TouchController : uint8_t { None, Chsc6x, Gt911, Ft5x06, Ft6336u, Gslx680 };

struct ViewableInsets {
  int top = 9;
  int right = 7;
  int bottom = 3;
  int left = 7;
};

struct TouchProfile {
  TouchController controller = TouchController::Gt911;
  bool hasHomeKey = true;
};

struct BoardProfile {
  const char* name = "xteink_x4_pro";
  DisplayController displayController = DisplayController::UC8179;
  uint16_t displayWidth = 800;
  uint16_t displayHeight = 480;
  ViewableInsets viewableInsets{};
  TouchProfile touch{};
  uint32_t displaySpiHz = 16000000;
  int8_t usbDetect = -1;
  int8_t batteryAdc = -1;
};

inline BoardProfile ACTIVE{};

inline void holdPowerRails() {}
inline bool hasTouch() { return true; }
inline bool hasHomeKey() { return true; }
inline bool isX4Pro() { return true; }
inline bool isX4Classic() { return false; }
inline bool isPaperMono() { return false; }
inline bool isSticky() { return false; }

}  // namespace BoardConfig
