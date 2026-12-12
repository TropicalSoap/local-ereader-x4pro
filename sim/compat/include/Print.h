#pragma once

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "WString.h"

class Print {
 public:
  virtual ~Print() = default;
  virtual void flush() {}
  virtual size_t write(uint8_t) = 0;
  virtual size_t write(const uint8_t* buffer, size_t size) {
    size_t written = 0;
    for (size_t i = 0; i < size; ++i) written += write(buffer[i]);
    return written;
  }
  size_t write(const char* text) { return text ? write(reinterpret_cast<const uint8_t*>(text), std::strlen(text)) : 0; }

  size_t print(const char* text) { return write(text); }
  size_t print(const String& text) { return write(text.c_str()); }
  size_t print(char c) { return write(static_cast<uint8_t>(c)); }
  size_t print(int value) { return print(String(value)); }
  size_t print(unsigned int value) { return print(String(value)); }
  size_t print(long value) { return print(String(value)); }
  size_t print(unsigned long value) { return print(String(value)); }
  size_t println(const char* text = "") {
    const size_t n = print(text);
    write('\n');
    return n + 1;
  }
  size_t println(const String& text) { return println(text.c_str()); }
  size_t printf(const char* format, ...) {
    char buffer[512];
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (n <= 0) return 0;
    return write(buffer);
  }
};

class Printable {
 public:
  virtual ~Printable() = default;
  virtual size_t printTo(Print& out) const = 0;
};
