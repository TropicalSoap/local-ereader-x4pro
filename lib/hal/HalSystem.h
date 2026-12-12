#pragma once

#include <cstdint>
#include <string>

namespace HalSystem {
struct StackFrame {
  uint32_t sp;
  uint32_t spp[8];
};

void begin();

// Dump panic info to SD card if necessary
void checkPanic();
// On a panic reboot, print the first ~2 KB of /crash_report.txt, then rename
// it to /crash_report.prev.txt. Other boots archive a leftover file without
// reprinting it.
void dumpCrashReport();
void clearPanic();

std::string getPanicInfo(bool full = false);
bool isRebootFromPanic();
}  // namespace HalSystem
