#pragma once

#include <cstddef>
#include <cstdint>

#include "WiFi.h"

class NetworkUDP {
 public:
  bool begin(uint16_t) { return false; }
  void stop() {}
  int parsePacket() { return 0; }
  int read(uint8_t*, size_t) { return 0; }
  int read(char* buffer, size_t len) { return read(reinterpret_cast<uint8_t*>(buffer), len); }
  bool beginPacket(const IPAddress&, uint16_t) { return false; }
  size_t write(const uint8_t*, size_t) { return 0; }
  bool endPacket() { return false; }
  IPAddress remoteIP() const { return IPAddress(); }
  uint16_t remotePort() const { return 0; }
};
