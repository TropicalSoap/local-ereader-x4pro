#pragma once

#include <stdint.h>

#include "WiFi.h"

enum class DNSReplyCode { NoError = 0, FormError = 1, ServerFailure = 2, NonExistentDomain = 3 };

class DNSServer {
 public:
  void setErrorReplyCode(DNSReplyCode) {}
  bool start(uint16_t, const char*, const IPAddress&) { return false; }
  void processNextRequest() {}
  void stop() {}
};
