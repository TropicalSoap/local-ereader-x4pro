#pragma once

// Defined before any translation unit so ArduinoJson enables the Arduino
// String/Stream converters the firmware uses. Matches Arduino.h.
#ifndef ARDUINO
#define ARDUINO 10812
#endif

#include <assert.h>

#ifdef __cplusplus
#include <cmath>
#endif

// Forced in before every translation unit of the host simulator (-include).
// Generated HTML headers use PROGMEM without including Arduino.h.

#ifndef PROGMEM
#define PROGMEM
#endif
#ifndef PSTR
#define PSTR(s) (s)
#endif
#ifndef RTC_NOINIT_ATTR
#define RTC_NOINIT_ATTR
#endif
#ifndef IRAM_ATTR
#define IRAM_ATTR
#endif
#ifndef DRAM_ATTR
#define DRAM_ATTR
#endif
#ifndef pgm_read_byte
#define pgm_read_byte(addr) (*reinterpret_cast<const uint8_t*>(addr))
#endif
#ifndef pgm_read_word
#define pgm_read_word(addr) (*reinterpret_cast<const uint16_t*>(addr))
#endif
#ifndef pgm_read_dword
#define pgm_read_dword(addr) (*reinterpret_cast<const uint32_t*>(addr))
#endif
#ifndef memcpy_P
#define memcpy_P(dest, src, n) memcpy((dest), (src), (n))
#endif
#ifndef memcmp_P
#define memcmp_P(a, b, n) memcmp((a), (b), (n))
#endif
#ifndef strncpy_P
#define strncpy_P(dest, src, n) strncpy((dest), (src), (n))
#endif
