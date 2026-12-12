#ifdef AURELIUS_HOST_SIM

#include <Arduino.h>
#include <HalGPIO.h>

#include <cstdlib>
#include <cstring>

namespace {
struct Edges {
  bool down[7] = {};
  bool pressed[7] = {};
  bool released[7] = {};
  unsigned long downAt[7] = {};
  bool touchDown = false;
  bool touchWasDown = false;
  bool touchWasReleased = false;
  bool touchWasTap = false;
  bool swipeLatched = false;
  float nx = 0;
  float ny = 0;
  float startNx = 0;
  float startNy = 0;
  float endNx = 0;
  float endNy = 0;
  unsigned long touchDownAt = 0;
  unsigned long lastTouchMs = 0;
  bool suppress = false;
};

Edges edges;

void latch(const bool (&want)[7], bool wantTouch, float nx, float ny) {
  const unsigned long now = millis();
  for (int i = 0; i < 7; ++i) {
    edges.pressed[i] = want[i] && !edges.down[i];
    edges.released[i] = !want[i] && edges.down[i];
    if (edges.pressed[i]) edges.downAt[i] = now;
    edges.down[i] = want[i];
  }
  edges.touchWasDown = wantTouch && !edges.touchDown;
  edges.touchWasReleased = !wantTouch && edges.touchDown && !edges.suppress;
  edges.swipeLatched = false;
  edges.touchWasTap = false;
  if (edges.touchWasDown) {
    edges.touchDownAt = now;
    edges.suppress = false;
    edges.startNx = nx;
    edges.startNy = ny;
  }
  if (!wantTouch && !edges.touchDown) edges.suppress = false;
  // Keep the last sample even on release so a swipe can report its end point.
  // A lift that omits coordinates would otherwise jump to the origin and look
  // like a long swipe.
  if (wantTouch || edges.touchDown) {
    edges.nx = nx;
    edges.ny = ny;
    edges.endNx = nx;
    edges.endNy = ny;
  }
  if (edges.touchWasReleased) {
    edges.lastTouchMs = now - edges.touchDownAt;
    const int adx = static_cast<int>((edges.endNx - edges.startNx) * 800.0f);
    const int ady = static_cast<int>((edges.endNy - edges.startNy) * 480.0f);
    const int absx = adx < 0 ? -adx : adx;
    const int absy = ady < 0 ? -ady : ady;
    // Match InputManager: 60 px minimum, 700 ms maximum.
    const bool isSwipe = edges.lastTouchMs <= 700 && (absx >= 60 || absy >= 60);
    edges.swipeLatched = isSwipe;
    edges.touchWasTap = !isSwipe;
  }
  edges.touchDown = wantTouch;
}

bool wantDown[7] = {};
bool wantTouch = false;
float wantNx = 0;
float wantNy = 0;
}  // namespace

void aureliusSimSetButton(int index, bool down) {
  if (index < 0 || index > 6) return;
  wantDown[index] = down;
}

void aureliusSimSetTouch(bool down, float nx, float ny) {
  wantTouch = down;
  wantNx = nx;
  wantNy = ny;
}

HalGPIO gpio;

bool HalGPIO::isXteinkDevice() const { return true; }
bool HalGPIO::hasEdgeSideButtons() const { return true; }

void HalGPIO::begin() { _deviceType = DeviceType::X4; }

void HalGPIO::update() { latch(wantDown, wantTouch, wantNx, wantNy); }

bool HalGPIO::isPressed(uint8_t buttonIndex) const { return buttonIndex < 7 && edges.down[buttonIndex]; }
bool HalGPIO::wasPressed(uint8_t buttonIndex) const { return buttonIndex < 7 && edges.pressed[buttonIndex]; }
bool HalGPIO::wasReleased(uint8_t buttonIndex) const { return buttonIndex < 7 && edges.released[buttonIndex]; }
bool HalGPIO::wasAnyPressed() const {
  for (bool bit : edges.pressed)
    if (bit) return true;
  return false;
}
bool HalGPIO::wasAnyReleased() const {
  for (bool bit : edges.released)
    if (bit) return true;
  return false;
}
unsigned long HalGPIO::getHeldTime() const {
  unsigned long held = 0;
  const unsigned long now = millis();
  for (int i = 0; i < 7; ++i) {
    if (edges.down[i] && now >= edges.downAt[i] && now - edges.downAt[i] > held) held = now - edges.downAt[i];
  }
  return held;
}
unsigned long HalGPIO::getPowerButtonHeldTime() const {
  if (!edges.down[BTN_POWER]) return 0;
  const unsigned long now = millis();
  return now >= edges.downAt[BTN_POWER] ? now - edges.downAt[BTN_POWER] : 0;
}
bool HalGPIO::rawInputActive() {
  for (bool bit : edges.down)
    if (bit) return true;
  return edges.touchDown;
}
bool HalGPIO::hasTouch() const { return true; }
bool HalGPIO::hasHomeKey() const { return true; }
bool HalGPIO::wasHomeKeyPressed() const { return false; }
bool HalGPIO::wasHomeKeyTapped() const { return false; }
bool HalGPIO::wasHomeKeyLongPressed() const { return false; }
bool HalGPIO::wasTouchTap(float& nx, float& ny) const {
  if (!edges.touchWasTap) return false;
  nx = edges.nx;
  ny = edges.ny;
  return true;
}
bool HalGPIO::wasTouchDown(float& nx, float& ny) const {
  if (!edges.touchWasDown) return false;
  nx = edges.nx;
  ny = edges.ny;
  return true;
}
bool HalGPIO::wasTouchReleased() const { return edges.touchWasReleased; }
bool HalGPIO::isTouchTapCandidate(float& nx, float& ny, unsigned long& heldMs) const {
  if (!edges.touchDown) return false;
  nx = edges.nx;
  ny = edges.ny;
  heldMs = millis() - edges.touchDownAt;
  return true;
}
bool HalGPIO::isTouchHeldAt(float& nx, float& ny) const {
  if (!edges.touchDown) return false;
  nx = edges.nx;
  ny = edges.ny;
  return true;
}
bool HalGPIO::wasTouchLongPress(float&, float&) const { return false; }
void HalGPIO::suppressTouchContact() { edges.suppress = true; }
unsigned long HalGPIO::lastTouchHeldMs() const { return edges.lastTouchMs; }
bool HalGPIO::wasSwipe(float& nxStart, float& nyStart, float& nxEnd, float& nyEnd) const {
  if (!edges.swipeLatched) return false;
  nxStart = edges.startNx;
  nyStart = edges.startNy;
  nxEnd = edges.endNx;
  nyEnd = edges.endNy;
  return true;
}
bool HalGPIO::wasTouchActivity() const { return edges.touchWasDown || edges.touchWasReleased || edges.touchDown; }
void HalGPIO::setSharedConfirmPowerShortPressEmitsPower(bool) {}
bool HalGPIO::verifyPowerButtonWakeup() { return true; }
bool HalGPIO::isUsbConnected() const { return false; }
bool HalGPIO::coldBootImpliesPowerButton() const { return false; }
bool HalGPIO::wasUsbStateChanged() const { return false; }
HalGPIO::WakeupReason HalGPIO::getWakeupReason() const {
  const char* env = std::getenv("AURELIUS_SIM_WAKEUP");
  if (env && std::strcmp(env, "power") == 0) return WakeupReason::PowerButton;
  return WakeupReason::AfterFlash;
}

#endif
