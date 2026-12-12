#pragma once

#include <cstddef>
#include <cstdint>

#include "WString.h"

enum WStype_t : int {
  WStype_ERROR = 0,
  WStype_DISCONNECTED = 1,
  WStype_CONNECTED = 2,
  WStype_TEXT = 3,
  WStype_BIN = 4,
};

using WebSocketServerEvent = void (*)(uint8_t num, WStype_t type, uint8_t* payload, size_t length);

class WebSocketsServer {
 public:
  explicit WebSocketsServer(uint16_t) {}
  void begin() {}
  void close() {}
  void loop() {}
  void onEvent(WebSocketServerEvent) {}
  void sendTXT(uint8_t, const char*) {}
  void sendTXT(uint8_t, const String&) {}
};
