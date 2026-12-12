#pragma once

#include <stddef.h>
#include <stdint.h>

#include "WString.h"

namespace base64 {
String encode(const uint8_t* data, size_t length);
String encode(const char* text);
}  // namespace base64
