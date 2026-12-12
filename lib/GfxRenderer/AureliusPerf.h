#pragma once

// Sim-only counters, compiled out of device firmware (no AURELIUS_PERF there).
#ifdef AURELIUS_PERF

#include <HalDisplay.h>
#include <HalStorage.h>
#include <Logging.h>

#include <cstdint>
#include <cstring>

struct AureliusPerf {
  static inline uint32_t fills = 0;
  static inline uint32_t texts = 0;
  static inline uint32_t lines = 0;
  static inline uint32_t pixels = 0;
  static inline uint32_t images = 0;
  // Last-seen HalStorageOps totals; each log line reports the delta since the previous one.
  static inline uint32_t sdOpensSeen = 0;
  static inline uint32_t sdWritesSeen = 0;
  static inline uint32_t sdMetaSeen = 0;
  static inline const char* screen = "";

  static void reset() {
    fills = 0;
    texts = 0;
    lines = 0;
    pixels = 0;
    images = 0;
  }

  static void setScreen(const char* name) { screen = name ? name : ""; }

  static void log(unsigned long elapsedMs, HalDisplay::RefreshMode mode) {
    const char* name = "FAST";
    if (mode == HalDisplay::FULL_REFRESH)
      name = "FULL";
    else if (mode == HalDisplay::HALF_REFRESH)
      name = "HALF";
#ifdef AURELIUS_HOST_SIM
    const uint32_t opens = HalStorageOps::opens - sdOpensSeen;
    const uint32_t writes = HalStorageOps::writes - sdWritesSeen;
    const uint32_t meta = HalStorageOps::meta - sdMetaSeen;
    sdOpensSeen = HalStorageOps::opens;
    sdWritesSeen = HalStorageOps::writes;
    sdMetaSeen = HalStorageOps::meta;
#else
    const uint32_t opens = 0, writes = 0, meta = 0;
#endif
    LOG_INF("PERF",
            "screen=%s dt_ms=%lu refresh=%s fills=%u texts=%u lines=%u pixels=%u images=%u sd_open=%u sd_write=%u "
            "sd_meta=%u",
            screen, elapsedMs, name, fills, texts, lines, pixels, images, opens, writes, meta);
#ifdef AURELIUS_HOST_SIM
    if (!bootLogged && screen[0] != '\0' &&
        (std::strcmp(screen, "home_carousel") == 0 || std::strcmp(screen, "home_grid") == 0 ||
         std::strcmp(screen, "reader") == 0)) {
      bootLogged = true;
      LOG_INF("PERF",
              "boot_complete target=%s t_ms=%lu total_sd_open=%u total_sd_write=%u total_sd_meta=%u total_sd_stat=%u",
              screen, millis(), HalStorageOps::opens, HalStorageOps::writes, HalStorageOps::meta, HalStorageOps::stats);
    }
#endif
    reset();
  }

  static inline bool bootLogged = false;
  static void logStage(const char* stage) {
#ifdef AURELIUS_HOST_SIM
    LOG_INF("PERF", "boot_stage=%s t_ms=%lu total_sd_open=%u total_sd_write=%u total_sd_meta=%u total_sd_stat=%u",
            stage, millis(), HalStorageOps::opens, HalStorageOps::writes, HalStorageOps::meta, HalStorageOps::stats);
#else
    (void)stage;
#endif
  }
};

#else

struct AureliusPerf {
  static void reset() {}
  static void setScreen(const char*) {}
  static void log(unsigned long, int) {}
  static void logStage(const char*) {}
};

#endif
