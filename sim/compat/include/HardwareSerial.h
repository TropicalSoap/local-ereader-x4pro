#pragma once

#include "Stream.h"

class HardwareSerial : public Stream {
 public:
  void begin(unsigned long) {}
  void end() {}
  void setTxTimeoutMs(uint32_t) {}
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
  size_t write(uint8_t b) override {
    std::fputc(b, stdout);
    return 1;
  }
  size_t write(const uint8_t* buffer, size_t size) override {
    std::fwrite(buffer, 1, size, stdout);
    return size;
  }
  operator bool() const { return true; }
};

extern HardwareSerial Serial;
