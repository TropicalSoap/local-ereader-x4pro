#pragma once

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

inline void esp_rom_printf(const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  vprintf(fmt, args);
  va_end(args);
}
inline void esp_rom_delay_us(uint32_t) {}
