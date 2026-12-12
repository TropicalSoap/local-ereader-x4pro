#pragma once

#include <cstddef>
#include <cstdint>

struct EspClass {
  uint32_t getFreeHeap() const;
  uint32_t getMaxAllocHeap() const;
  uint32_t getMinFreeHeap() const;
  uint32_t getFreePsram() const;
  uint32_t getPsramSize() const;
  uint32_t getFlashChipSize() const;
  uint32_t getChipRevision() const;
  const char* getChipModel() const;
  void restart();
};

extern EspClass ESP;

void enableLoopWDT();
void feedLoopWDT();
