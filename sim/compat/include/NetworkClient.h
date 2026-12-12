#pragma once

#include <cstddef>
#include <cstdint>

#include "Print.h"

class NetworkClient : public Print {
 public:
  size_t write(uint8_t) override { return 0; }
  size_t write(const uint8_t*, size_t size) override { return size; }
  template <typename T>
  size_t write(T&) {
    return 0;
  }
  explicit operator bool() const { return false; }
  void stop() {}
  void clear() {}
  bool connected() const { return false; }
};
