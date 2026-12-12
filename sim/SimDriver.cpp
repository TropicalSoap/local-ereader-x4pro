#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalGPIO.h>
#include <RenderLock.h>
#include <activities/Activity.h>
#include <malloc.h>

#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

extern GfxRenderer renderer;
extern uint32_t aureliusSimFrameGeneration();
extern const uint8_t* aureliusSimFramebuffer();
extern void aureliusSimSetButton(int index, bool down);
extern void aureliusSimSetTouch(bool down, float nx, float ny);
extern bool aureliusWriteGrayPng(const char* path, const uint8_t* framebuffer, int width, int height);
extern bool aureliusWriteLogicalPng(const char* path, const uint8_t* framebuffer, int orientation);
extern bool aureliusWriteLayoutJson(const char* path, int width, int height, int orientation, const char* activity);

namespace {
std::mutex queueMu;
std::condition_variable queueCv;
std::queue<std::string> lines;
std::atomic<bool> inputEof{false};
std::atomic<bool> quit{false};

enum class Phase { None, ReleaseButton, ReleaseTouch, HoldButton, Idle, SwipeDrag };
Phase phase = Phase::None;
int pendingButton = -1;
float pendingTouchNx = 0;
float pendingTouchNy = 0;
float swipeEndNx = 0;
float swipeEndNy = 0;
std::chrono::steady_clock::time_point phaseStart;
std::chrono::steady_clock::time_point quietSince;
std::chrono::milliseconds phaseLength{0};
uint32_t idleGeneration = 0;

// Idle ends once no frame has been presented and no render has held the lock
// for phaseLength. The loop keeps running meanwhile, so deferred work lands.
bool idleDone() {
  const auto now = std::chrono::steady_clock::now();
  const uint32_t gen = aureliusSimFrameGeneration();
  if (gen != idleGeneration || RenderLock::peek()) {
    idleGeneration = gen;
    quietSince = now;
  }
  if (now - quietSince >= phaseLength) return true;
  if (now - phaseStart > std::chrono::seconds(30)) {
    std::fprintf(stderr, "sim: idle timed out\n");
    return true;
  }
  return false;
}

int buttonIndex(const std::string& name) {
  if (name == "back") return HalGPIO::BTN_BACK;
  if (name == "confirm") return HalGPIO::BTN_CONFIRM;
  if (name == "left") return HalGPIO::BTN_LEFT;
  if (name == "right") return HalGPIO::BTN_RIGHT;
  if (name == "up") return HalGPIO::BTN_UP;
  if (name == "down") return HalGPIO::BTN_DOWN;
  if (name == "power") return HalGPIO::BTN_POWER;
  return -1;
}

void logicalToNormalized(int x, int y, float& nx, float& ny) {
  constexpr int panelW = 800;
  constexpr int panelH = 480;
  int phyX = x;
  int phyY = y;
  switch (renderer.getOrientation()) {
    case GfxRenderer::Portrait:
      phyX = y;
      phyY = panelH - 1 - x;
      break;
    case GfxRenderer::PortraitInverted:
      phyX = panelW - 1 - y;
      phyY = x;
      break;
    case GfxRenderer::LandscapeClockwise:
      phyX = panelW - 1 - x;
      phyY = panelH - 1 - y;
      break;
    case GfxRenderer::LandscapeCounterClockwise:
    default:
      phyX = x;
      phyY = y;
      break;
  }
  if (phyX < 0) phyX = 0;
  if (phyY < 0) phyY = 0;
  if (phyX > panelW - 1) phyX = panelW - 1;
  if (phyY > panelH - 1) phyY = panelH - 1;
  nx = (static_cast<float>(phyX) + 0.5f) / panelW;
  ny = (static_cast<float>(phyY) + 0.5f) / panelH;
}

void waitForPresentedFrame() {
  const uint32_t startGen = aureliusSimFrameGeneration();
  const auto t0 = std::chrono::steady_clock::now();
  bool sawBusy = false;
  while (true) {
    const bool busy = RenderLock::peek();
    if (busy) sawBusy = true;
    const uint32_t gen = aureliusSimFrameGeneration();
    const auto elapsed = std::chrono::steady_clock::now() - t0;
    if (!busy && gen > startGen) return;
    if (!busy && sawBusy) return;
    if (!busy && elapsed > std::chrono::milliseconds(300) && gen == startGen) return;
    if (elapsed > std::chrono::seconds(30)) {
      std::fprintf(stderr, "sim: screenshot timed out waiting for a frame\n");
      return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
}

bool takeLine(std::string& line) {
  std::unique_lock<std::mutex> lock(queueMu);
  queueCv.wait(lock, [] { return !lines.empty() || inputEof.load(); });
  if (lines.empty()) return false;
  line = std::move(lines.front());
  lines.pop();
  return true;
}

void readerThread() {
  std::string line;
  while (std::getline(std::cin, line)) {
    {
      std::lock_guard<std::mutex> lock(queueMu);
      lines.push(std::move(line));
    }
    queueCv.notify_one();
  }
  inputEof = true;
  queueCv.notify_one();
}

std::thread inputThread;
bool inputStarted = false;
bool primed = false;
}  // namespace

bool aureliusSimShouldQuit() { return quit.load(); }

bool aureliusSimBeforeLoop() {
  // setup() queues Home before the first loop. Let that replace run before
  // the script reads a command, or the first screenshot is still the splash.
  if (!primed) {
    primed = true;
    return true;
  }
  if (!inputStarted) {
    inputStarted = true;
    inputThread = std::thread(readerThread);
    inputThread.detach();
  }
  if (quit.load()) return false;
  if (phase == Phase::ReleaseButton) {
    aureliusSimSetButton(pendingButton, false);
    phase = Phase::None;
    return true;
  }
  if (phase == Phase::ReleaseTouch) {
    aureliusSimSetTouch(false, pendingTouchNx, pendingTouchNy);
    phase = Phase::None;
    return true;
  }
  if (phase == Phase::SwipeDrag) {
    pendingTouchNx = swipeEndNx;
    pendingTouchNy = swipeEndNy;
    aureliusSimSetTouch(true, swipeEndNx, swipeEndNy);
    phase = Phase::ReleaseTouch;
    return true;
  }
  if (phase == Phase::HoldButton) {
    if (std::chrono::steady_clock::now() - phaseStart < phaseLength) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      return true;
    }
    aureliusSimSetButton(pendingButton, false);
    phase = Phase::None;
    return true;
  }
  if (phase == Phase::Idle) {
    if (!idleDone()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      return true;
    }
    phase = Phase::None;
  }

  std::string line;
  while (takeLine(line)) {
    size_t start = 0;
    while (start < line.size() && std::isspace(static_cast<unsigned char>(line[start]))) ++start;
    if (start >= line.size() || line[start] == '#') continue;
    const std::string cmd = line.substr(start);
    if (cmd.rfind("press ", 0) == 0) {
      const int index = buttonIndex(cmd.substr(6));
      if (index < 0) {
        std::fprintf(stderr, "sim: unknown button in '%s'\n", cmd.c_str());
        continue;
      }
      aureliusSimSetButton(index, true);
      pendingButton = index;
      phase = Phase::ReleaseButton;
      return true;
    }
    if (cmd.rfind("tap ", 0) == 0) {
      int x = 0;
      int y = 0;
      if (std::sscanf(cmd.c_str(), "tap %d %d", &x, &y) != 2) {
        std::fprintf(stderr, "sim: bad tap '%s'\n", cmd.c_str());
        continue;
      }
      float nx = 0;
      float ny = 0;
      logicalToNormalized(x, y, nx, ny);
      pendingTouchNx = nx;
      pendingTouchNy = ny;
      aureliusSimSetTouch(true, nx, ny);
      phase = Phase::ReleaseTouch;
      return true;
    }
    if (cmd.rfind("swipe ", 0) == 0) {
      int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
      if (std::sscanf(cmd.c_str(), "swipe %d %d %d %d", &x1, &y1, &x2, &y2) != 4) {
        std::fprintf(stderr, "sim: bad swipe '%s'\n", cmd.c_str());
        continue;
      }
      float nx1 = 0, ny1 = 0, nx2 = 0, ny2 = 0;
      logicalToNormalized(x1, y1, nx1, ny1);
      logicalToNormalized(x2, y2, nx2, ny2);
      pendingTouchNx = nx1;
      pendingTouchNy = ny1;
      swipeEndNx = nx2;
      swipeEndNy = ny2;
      aureliusSimSetTouch(true, nx1, ny1);
      phase = Phase::SwipeDrag;
      return true;
    }
    if (cmd.rfind("wait ", 0) == 0) {
      int ms = 0;
      if (std::sscanf(cmd.c_str(), "wait %d", &ms) == 1 && ms > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
      }
      return true;
    }
    if (cmd.rfind("idle ", 0) == 0) {
      int ms = 0;
      if (std::sscanf(cmd.c_str(), "idle %d", &ms) != 1 || ms <= 0) {
        std::fprintf(stderr, "sim: bad idle '%s'\n", cmd.c_str());
        continue;
      }
      phaseStart = quietSince = std::chrono::steady_clock::now();
      phaseLength = std::chrono::milliseconds(ms);
      idleGeneration = aureliusSimFrameGeneration();
      phase = Phase::Idle;
      return true;
    }
    if (cmd.rfind("hold ", 0) == 0) {
      char name[16] = {};
      int ms = 0;
      const int index = std::sscanf(cmd.c_str(), "hold %15s %d", name, &ms) == 2 ? buttonIndex(name) : -1;
      if (index < 0 || ms <= 0) {
        std::fprintf(stderr, "sim: bad hold '%s'\n", cmd.c_str());
        continue;
      }
      aureliusSimSetButton(index, true);
      pendingButton = index;
      phaseStart = std::chrono::steady_clock::now();
      phaseLength = std::chrono::milliseconds(ms);
      phase = Phase::HoldButton;
      return true;
    }
    if (cmd == "heap") {
      const struct mallinfo2 info = mallinfo2();
      std::fprintf(stderr, "sim: heap %zu\n", info.uordblks);
      continue;
    }
    if (cmd.rfind("screenshot ", 0) == 0) {
      std::string rest = cmd.substr(11);
      while (!rest.empty() && std::isspace(static_cast<unsigned char>(rest.front()))) rest.erase(rest.begin());
      while (!rest.empty() && std::isspace(static_cast<unsigned char>(rest.back()))) rest.pop_back();
      bool raw = false;
      if (rest.rfind("raw ", 0) == 0) {
        raw = true;
        rest = rest.substr(4);
      } else if (rest.rfind("physical ", 0) == 0) {
        raw = true;
        rest = rest.substr(9);
      }
      while (!rest.empty() && std::isspace(static_cast<unsigned char>(rest.front()))) rest.erase(rest.begin());
      const std::string& path = rest;
      waitForPresentedFrame();
      const RenderLock captureLock;
      const uint8_t* fb = aureliusSimFramebuffer();
      bool ok = false;
      int outW = 0;
      int outH = 0;
      if (raw) {
        outW = HalDisplay::DISPLAY_WIDTH;
        outH = HalDisplay::DISPLAY_HEIGHT;
        ok = fb && aureliusWriteGrayPng(path.c_str(), fb, outW, outH);
      } else {
        const int orientation = static_cast<int>(renderer.getOrientation());
        const bool landscape = orientation == static_cast<int>(GfxRenderer::LandscapeClockwise) ||
                               orientation == static_cast<int>(GfxRenderer::LandscapeCounterClockwise);
        outW = landscape ? HalDisplay::DISPLAY_WIDTH : HalDisplay::DISPLAY_HEIGHT;
        outH = landscape ? HalDisplay::DISPLAY_HEIGHT : HalDisplay::DISPLAY_WIDTH;
        ok = fb && aureliusWriteLogicalPng(path.c_str(), fb, orientation);
        const size_t dot = path.rfind(".png");
        const std::string layoutPath = (dot == std::string::npos ? path : path.substr(0, dot)) + ".layout.json";
        if (ok && !aureliusWriteLayoutJson(layoutPath.c_str(), outW, outH, orientation,
                                           activityManager.currentActivityName())) {
          std::fprintf(stderr, "sim: layout dump failed: %s\n", layoutPath.c_str());
        }
      }
      if (!ok) {
        std::fprintf(stderr, "sim: screenshot failed: %s\n", path.c_str());
      } else if (raw) {
        std::fprintf(stderr, "sim: wrote %s (%dx%d physical)\n", path.c_str(), outW, outH);
      } else {
        std::fprintf(stderr, "sim: wrote %s (%dx%d logical)\n", path.c_str(), outW, outH);
      }
      return true;
    }
    if (cmd == "quit") {
      quit = true;
      return false;
    }
    std::fprintf(stderr, "sim: unknown command '%s'\n", cmd.c_str());
  }
  quit = true;
  return false;
}
