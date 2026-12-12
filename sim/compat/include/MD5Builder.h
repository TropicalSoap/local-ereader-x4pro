#pragma once

#include <stddef.h>
#include <stdint.h>

#include "WString.h"

class MD5Builder {
 public:
  void begin();
  void add(const uint8_t* data, size_t len);
  void add(const char* text);
  void calculate();
  String toString() const;

 private:
  uint32_t state_[4] = {};
  uint64_t bitCount_ = 0;
  uint8_t buffer_[64] = {};
  uint8_t digest_[16] = {};
  bool done_ = false;
};
