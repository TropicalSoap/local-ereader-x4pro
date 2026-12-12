#ifdef AURELIUS_HOST_SIM

#include <HalDisplay.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace {
constexpr uint32_t kBufferBytes = HalDisplay::BUFFER_SIZE;
uint8_t* frame = nullptr;
bool inverted = false;
bool lent = false;
std::atomic<uint32_t> generation{0};

// AURELIUS_SIM_REFRESH_MS holds each update for that long, as a panel refresh
// holds the render task, so input that lands mid-refresh can be scripted.
int refreshHoldMs() {
  static const int ms = [] {
    const char* env = std::getenv("AURELIUS_SIM_REFRESH_MS");
    return env ? std::max(0, std::atoi(env)) : 0;
  }();
  return ms;
}

void ensureFrame() {
  if (frame) return;
  frame = static_cast<uint8_t*>(std::malloc(kBufferBytes));
  if (!frame) return;
  std::memset(frame, 0xFF, kBufferBytes);
}
}  // namespace

uint32_t aureliusSimFrameGeneration() { return generation.load(); }
const uint8_t* aureliusSimFramebuffer() { return frame; }

HalDisplay display;

HalDisplay::HalDisplay() = default;
HalDisplay::~HalDisplay() = default;

HalDisplay::Controller HalDisplay::getController() const { return BoardConfig::ACTIVE.displayController; }

HalDisplay::GrayscaleCapabilities HalDisplay::grayscaleCapabilities(GrayscaleMode) const {
  return GrayscaleCapabilities{};
}

void HalDisplay::begin(bool) {
  ensureFrame();
  if (frame) std::memset(frame, 0xFF, kBufferBytes);
}

void HalDisplay::clearScreen(uint8_t color) const {
  ensureFrame();
  if (frame && !lent) std::memset(frame, color, kBufferBytes);
}

void HalDisplay::drawImage(const uint8_t*, uint16_t, uint16_t, uint16_t, uint16_t, bool) const {}
void HalDisplay::drawImageTransparent(const uint8_t*, uint16_t, uint16_t, uint16_t, uint16_t, bool) const {}

void HalDisplay::displayBuffer(RefreshMode, bool) {
  ensureFrame();
  generation.fetch_add(1);
  if (const int ms = refreshHoldMs()) std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}
void HalDisplay::displayBufferAsync(RefreshMode mode) { displayBuffer(mode, false); }
void HalDisplay::waitRefreshComplete() {}
bool HalDisplay::supportsAsyncRefresh() const { return false; }
bool HalDisplay::supportsAsyncGrayscaleBase() const { return false; }
void HalDisplay::refreshDisplay(RefreshMode mode, bool turnOffScreen) { displayBuffer(mode, turnOffScreen); }

void HalDisplay::setInverted(bool next) { inverted = next; }
bool HalDisplay::toggleInverted() {
  inverted = !inverted;
  return inverted;
}
bool HalDisplay::isInverted() const { return inverted; }
void HalDisplay::deepSleep() {}

uint8_t* HalDisplay::getFrameBuffer() const {
  ensureFrame();
  return frame;
}

uint8_t* HalDisplay::lendFrameBufferStorage(uint32_t* sizeOut) {
  if (lent || !frame) return nullptr;
  lent = true;
  if (sizeOut) *sizeOut = kBufferBytes;
  return frame;
}

void HalDisplay::returnFrameBufferStorage() {
  if (!lent) return;
  lent = false;
  if (frame) std::memset(frame, 0xFF, kBufferBytes);
}

void HalDisplay::preconditionGrayscale() {}
void HalDisplay::preconditionGrayscale(uint16_t, uint16_t, uint16_t, uint16_t) {}
void HalDisplay::displayGrayscaleBase(RefreshMode fallback, bool turnOffScreen) {
  displayBuffer(fallback, turnOffScreen);
}
bool HalDisplay::displayGrayscaleBase(GrayscaleMode, RefreshMode fallback, bool turnOffScreen) {
  displayBuffer(fallback, turnOffScreen);
  return false;
}
void HalDisplay::copyGrayscaleBuffers(const uint8_t*, const uint8_t*) {}
void HalDisplay::copyGrayscaleLsbBuffers(const uint8_t*) {}
void HalDisplay::copyGrayscaleMsbBuffers(const uint8_t*) {}
void HalDisplay::cleanupGrayscaleBuffers(const uint8_t*) {}
void HalDisplay::displayGrayBuffer(bool) {}
void HalDisplay::writeGrayscalePlaneStrip(bool, const uint8_t*, uint16_t, uint16_t) {}
bool HalDisplay::supportsStripGrayscale() const { return false; }
bool HalDisplay::combinesGrayscaleBase() const { return false; }

uint16_t HalDisplay::getDisplayWidth() const { return DISPLAY_WIDTH; }
uint16_t HalDisplay::getDisplayHeight() const { return DISPLAY_HEIGHT; }
uint16_t HalDisplay::getDisplayWidthBytes() const { return DISPLAY_WIDTH_BYTES; }
uint32_t HalDisplay::getBufferSize() const { return BUFFER_SIZE; }

#endif
