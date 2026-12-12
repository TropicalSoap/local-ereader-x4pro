#pragma once

#include <stdint.h>

class SPIClass {
 public:
  void begin(int8_t = -1, int8_t = -1, int8_t = -1, int8_t = -1) {}
  void end() {}
};

extern SPIClass SPI;
