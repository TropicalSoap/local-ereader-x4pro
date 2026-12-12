#include "BuildScratch.h"

#include <Logging.h>

#include <mutex>

namespace buildscratch {
namespace {
std::mutex scratchMutex;
uint8_t* block = nullptr;
size_t blockLen = 0;
bool claimed = false;
}  // namespace

void lend(uint8_t* buf, const size_t len) {
  std::lock_guard<std::mutex> lock(scratchMutex);
  if (block) {
    LOG_ERR("SCR", "Build scratch lent twice; ignoring second lend");
    return;
  }
  block = buf;
  blockLen = len;
  claimed = false;
}

void reclaim() {
  std::lock_guard<std::mutex> lock(scratchMutex);
  if (claimed) {
    // A consumer still holds the block. The storage stays valid (it is the
    // framebuffer allocation, never freed) but its contents are about to be
    // clobbered; the consumer's output will be garbage. Loud log so a
    // lifetime bug is visible instead of a silent corrupt decode.
    LOG_ERR("SCR", "Build scratch reclaimed while still claimed");
  }
  block = nullptr;
  blockLen = 0;
  claimed = false;
}

uint8_t* claim(const size_t minLen, size_t* lenOut) {
  std::lock_guard<std::mutex> lock(scratchMutex);
  if (!block || blockLen < minLen || claimed) return nullptr;
  claimed = true;
  if (lenOut) *lenOut = blockLen;
  return block;
}

void release(const uint8_t* p) {
  std::lock_guard<std::mutex> lock(scratchMutex);
  if (p && p == block) claimed = false;
}

}  // namespace buildscratch
