#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cmath>

#include "Esp.h"
#include "HardwareSerial.h"
#include "Print.h"
#include "Stream.h"
#include "WString.h"
#include "esp_system.h"

// Present so third-party libraries that branch on ARDUINO still compile.
// ARDUINO_ARCH_ESP32 stays undefined: that path is the device USB/OTA code.
#ifndef ARDUINO
#define ARDUINO 10812
#endif

using byte = uint8_t;

#ifndef LOW
#define LOW 0
#endif
#ifndef HIGH
#define HIGH 1
#endif
#ifndef INPUT
#define INPUT 0x01
#endif
#ifndef OUTPUT
#define OUTPUT 0x03
#endif
#ifndef INPUT_PULLUP
#define INPUT_PULLUP 0x05
#endif
#ifndef OUTPUT_OPEN_DRAIN
#define OUTPUT_OPEN_DRAIN 0x04
#endif

#ifndef DEC
#define DEC 10
#endif
#ifndef HEX
#define HEX 16
#endif

class __FlashStringHelper;
#ifndef F
#define F(stringLiteral) (reinterpret_cast<const __FlashStringHelper*>(PSTR(stringLiteral)))
#endif

// libc random() takes no arguments. Arduino's random(max) / random(min, max)
// are the calls the UI uses for wallpaper selection.
inline long random(long howBig) { return howBig > 0 ? static_cast<long>(::rand() % howBig) : 0; }
inline long random(long howSmall, long howBig) {
  if (howSmall >= howBig) return howSmall;
  return howSmall + random(howBig - howSmall);
}
inline void randomSeed(unsigned long seed) { ::srand(static_cast<unsigned int>(seed)); }

unsigned long millis();
unsigned long micros();
void delay(unsigned long ms);
void delayMicroseconds(unsigned int us);
void yield();
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t value);
int digitalRead(uint8_t pin);

#ifndef PI
#define PI 3.14159265358979323846
#endif
