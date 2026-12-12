#ifndef AURELIUS_HOST_SIM
#include "HalSystem.h"

#include <BoardConfig.h>

#include <cstring>
#include <string>

#include "Arduino.h"
#include "HalStorage.h"
#include "Logging.h"
#include "esp_debug_helpers.h"
#include "esp_memory_utils.h"
#include "esp_private/esp_cpu_internal.h"
#include "esp_private/esp_system_attr.h"
#include "esp_private/panic_internal.h"
#if !__riscv
#include <xtensa_context.h>  // XtExcFrame for the stack capture below
#endif

#define MAX_PANIC_STACK_DEPTH 32
#define PANIC_CAPTURE_MAGIC 0x50414E49u

RTC_NOINIT_ATTR char panicMessage[256];
RTC_NOINIT_ATTR HalSystem::StackFrame panicStack[MAX_PANIC_STACK_DEPTH];
// RTC_NOINIT is uninitialized on cold boot, so only this exact marker proves a
// panic diagnostic was captured before the reset.
RTC_NOINIT_ATTR volatile uint32_t panicCaptureMarker;
// Ordinary BSS copy for this boot's crash screen. RTC panicMessage is cleared
// after a successful SD dump so a later WDT cannot show the previous abort.
static char panicUiMessage[256];

extern "C" {

void __real_panic_abort(const char* message);
void __real_panic_print_backtrace(const void* frame, int core);

static DRAM_ATTR const char PANIC_REASON_UNKNOWN[] = "(unknown panic reason)";
void IRAM_ATTR __wrap_panic_abort(const char* message) {
  if (!message) message = PANIC_REASON_UNKNOWN;
  // IRAM-safe bounded copy (strncpy is not IRAM-safe in panic context)
  int i = 0;
  for (; i < (int)sizeof(panicMessage) - 1 && message[i]; i++) {
    panicMessage[i] = message[i];
  }
  panicMessage[i] = '\0';
  panicCaptureMarker = PANIC_CAPTURE_MAGIC;

  __real_panic_abort(message);
}

void IRAM_ATTR __wrap_panic_print_backtrace(const void* frame, int core) {
  if (!frame) {
    __real_panic_print_backtrace(frame, core);
    return;
  }

  for (size_t i = 0; i < MAX_PANIC_STACK_DEPTH; i++) {
    panicStack[i].sp = 0;
  }

  // Stack window dump, mirroring components/esp_system/port/arch/*/panic_arch.c.
  // Hardware exceptions never reach __wrap_panic_abort, so on both
  // architectures this dump is the only diagnostic a crash leaves on-device.
#if __riscv
  const uint32_t sp = (uint32_t)((RvExcFrame*)frame)->sp;
#else
  const uint32_t sp = (uint32_t)((XtExcFrame*)frame)->a1;
#endif
  constexpr uint32_t captureBytes = 1024;
  const void* stackStart = reinterpret_cast<const void*>(sp);
  const void* stackEnd = reinterpret_cast<const void*>(sp + captureBytes - 1);
  // Internal DRAM is the usual task-stack home. On the X4 Pro (S3 + PSRAM)
  // a task stack can live in external RAM; refusing that range used to leave
  // crash_report.txt with an empty stack dump after a memory abort.
  const bool stackInDram = esp_ptr_in_dram(stackStart) && esp_ptr_in_dram(stackEnd);
  const bool stackInPsram = esp_ptr_external_ram(stackStart) && esp_ptr_external_ram(stackEnd);
  if (!esp_stack_ptr_is_sane(sp) || sp > UINT32_MAX - captureBytes || !(stackInDram || stackInPsram)) {
    __real_panic_print_backtrace(frame, core);
    return;
  }
  const int per_line = 8;
  int depth = 0;
  for (int x = 0; x < captureBytes; x += per_line * sizeof(uint32_t)) {
    uint32_t* spp = (uint32_t*)(sp + x);
    panicStack[depth].sp = sp + x;
    for (int y = 0; y < per_line; y++) {
      panicStack[depth].spp[y] = spp[y];
    }

    depth++;
    if (depth >= MAX_PANIC_STACK_DEPTH) {
      break;
    }
  }
  panicCaptureMarker = PANIC_CAPTURE_MAGIC;

  __real_panic_print_backtrace(frame, core);
}
}

namespace HalSystem {

static constexpr char kCrashReportPath[] = "/crash_report.txt";
static constexpr char kCrashReportPrevPath[] = "/crash_report.prev.txt";
static constexpr size_t kCrashDumpBytes = 2048;

static bool archiveCrashReport() {
  if (!Storage.exists(kCrashReportPath)) return false;
  Storage.remove(kCrashReportPrevPath);
  if (!Storage.rename(kCrashReportPath, kCrashReportPrevPath)) {
    LOG_INF("SYS", "crash report archive failed");
    return false;
  }
  LOG_INF("SYS", "archived crash report");
  return true;
}

static const char* resetReasonName(esp_reset_reason_t reason);

void begin() {
  // On a panic reboot, preserve diagnostics until checkPanic() has tried to write them to the SD card.
  // Ordinary boots clear any stale retained diagnostics.
  if (!isRebootFromPanic()) {
    clearPanic();
  } else {
    // Panic reboot: preserve logs and panic info, but clamp logHead in case the
    // panic occurred before begin() ever ran (e.g. in a static constructor).
    // If logHead was out of range, logMessages is also garbage — clear it so
    // getLastLogs() does not dump corrupt data into the crash report.
    if (sanitizeLogHead()) {
      clearLastLogs();
    }
  }
}

void checkPanic() {
  if (!isRebootFromPanic()) return;

  auto file = Storage.open(kCrashReportPath, O_WRITE | O_CREAT | O_TRUNC);
  if (!file) {
    LOG_ERR("SYS", "Failed to open crash_report.txt for writing");
    return;
  }

  // Stream the report. Building one std::string after a heap abort can abort
  // again; a stack buffer plus Print writes cannot.
  char line[192];
  file.print("CrossPoint version: " CROSSPOINT_VERSION "\n");
  snprintf(line, sizeof(line), "Board: %s\n", BoardConfig::ACTIVE.name ? BoardConfig::ACTIVE.name : "?");
  file.print(line);
#if CONFIG_IDF_TARGET_ESP32S3
  file.print("Chip: esp32s3\n");
#elif CONFIG_IDF_TARGET_ESP32C3
  file.print("Chip: esp32c3\n");
#else
  file.print("Chip: other\n");
#endif
  snprintf(line, sizeof(line), "Heap after reboot: free=%u min=%u maxAlloc=%u\n",
           static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(ESP.getMinFreeHeap()),
           static_cast<unsigned>(ESP.getMaxAllocHeap()));
  file.print(line);
  snprintf(line, sizeof(line), "PSRAM: size=%u free=%u\n", static_cast<unsigned>(ESP.getPsramSize()),
           static_cast<unsigned>(ESP.getFreePsram()));
  file.print(line);
  const esp_reset_reason_t resetReason = esp_reset_reason();
  snprintf(line, sizeof(line), "\nReset reason: %s\n", resetReasonName(resetReason));
  file.print(line);
  file.print("\nPanic reason: ");
  if (panicMessage[0]) {
    file.print(panicMessage);
  } else if (resetReason == ESP_RST_TASK_WDT || resetReason == ESP_RST_INT_WDT || resetReason == ESP_RST_WDT) {
    file.print("(none captured — watchdog lockup, last logs below)");
  } else if (resetReason == ESP_RST_BROWNOUT) {
    file.print("(none captured — brownout)");
  } else if (resetReason == ESP_RST_CPU_LOCKUP) {
    file.print("(none captured — CPU lockup)");
  } else {
    file.print("(none captured)");
  }
  file.print("\n\nLast logs:\n");
  file.print(getLastLogs().c_str());
  file.print("\n\nStack memory:\n");
  bool anyStack = false;
  for (size_t i = 0; i < MAX_PANIC_STACK_DEPTH; i++) {
    if (panicStack[i].sp == 0) break;
    anyStack = true;
    int n = snprintf(line, sizeof(line), "0x%08X:", static_cast<unsigned>(panicStack[i].sp));
    for (size_t j = 0; j < 8 && n > 0 && static_cast<size_t>(n) < sizeof(line) - 12; j++) {
      n += snprintf(line + n, sizeof(line) - static_cast<size_t>(n), " 0x%08X",
                    static_cast<unsigned>(panicStack[i].spp[j]));
    }
    if (n > 0 && static_cast<size_t>(n) < sizeof(line) - 2) {
      line[n++] = '\n';
      line[n] = '\0';
    }
    file.print(line);
  }
  if (!anyStack) {
    file.print("(no stack — watchdog, brownout, or lockup reset without a panic hook)\n");
  }
  file.close();
  std::memcpy(panicUiMessage, panicMessage, sizeof(panicUiMessage));
  panicUiMessage[sizeof(panicUiMessage) - 1] = '\0';
  clearPanic();
  LOG_INF("SYS", "Dumped panic info to SD card");
}

void dumpCrashReport() {
  if (!Storage.ready()) {
    LOG_INF("SYS", "crash report skipped (storage not ready)");
    return;
  }

  if (!isRebootFromPanic()) {
    logSerialBeginDump();
    archiveCrashReport();
    logSerialEndDump();
    return;
  }

  HalFile file = Storage.open(kCrashReportPath, O_RDONLY);
  if (!file) {
    LOG_INF("SYS", "crash report missing");
    return;
  }

  const size_t size = file.fileSize();
  if (size == 0) {
    file.close();
    LOG_INF("SYS", "crash report empty");
    return;
  }

  logSerialBeginDump();
  LOG_INF("SYS", "--- crash report ---");
  LOG_INF("SYS", "crash report %u bytes", static_cast<unsigned>(size));
  char line[192];
  size_t lineLen = 0;
  size_t remaining = size < kCrashDumpBytes ? size : kCrashDumpBytes;
  while (remaining > 0) {
    char chunk[128];
    const size_t want = remaining < sizeof(chunk) ? remaining : sizeof(chunk);
    const int n = file.read(chunk, want);
    if (n <= 0) break;
    remaining -= static_cast<size_t>(n);
    for (int i = 0; i < n; ++i) {
      if (chunk[i] == '\n') {
        if (lineLen > 0 && line[lineLen - 1] == '\r') --lineLen;
        line[lineLen] = '\0';
        if (lineLen > 0) LOG_INF("SYS", "%s", line);
        lineLen = 0;
      } else if (lineLen + 1 < sizeof(line)) {
        line[lineLen++] = chunk[i];
      }
    }
  }
  if (lineLen > 0) {
    if (line[lineLen - 1] == '\r') --lineLen;
    line[lineLen] = '\0';
    if (lineLen > 0) LOG_INF("SYS", "%s", line);
  }
  file.close();
  LOG_INF("SYS", "--- crash report end ---");
  logSerialEndDump();
  archiveCrashReport();
}

void clearPanic() {
  panicCaptureMarker = 0;
  panicMessage[0] = '\0';
  for (size_t i = 0; i < MAX_PANIC_STACK_DEPTH; i++) {
    panicStack[i].sp = 0;
  }
  clearLastLogs();
}

static const char* resetReasonName(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_PANIC:
      return "PANIC (exception/abort)";
    case ESP_RST_CPU_LOCKUP:
      return "CPU_LOCKUP";
    case ESP_RST_INT_WDT:
      return "INT_WDT";
    case ESP_RST_TASK_WDT:
      return "TASK_WDT";
    case ESP_RST_WDT:
      return "WDT (other)";
    case ESP_RST_BROWNOUT:
      return "BROWNOUT";
    case ESP_RST_POWERON:
      return "POWERON";
    case ESP_RST_SW:
      return "SW";
    case ESP_RST_DEEPSLEEP:
      return "DEEPSLEEP";
    default:
      return "OTHER";
  }
}

std::string getPanicInfo(bool full) {
  if (!full) {
    if (panicUiMessage[0]) return panicUiMessage;
    if (panicMessage[0]) return panicMessage;
    return resetReasonName(esp_reset_reason());
  } else {
    std::string info;

    info += "CrossPoint version: " CROSSPOINT_VERSION;
    // A lockup or hardware watchdog resets without running any panic hook, so
    // the reason and stack come back empty; the reset cause is then the only
    // way to tell those apart from a true panic.
    info += "\n\nReset reason: " + std::string(resetReasonName(esp_reset_reason()));
    info += "\n\nPanic reason: " + std::string(panicMessage);
    info += "\n\nLast logs:\n" + getLastLogs();
    info += "\n\nStack memory:\n";

    auto toHex = [](uint32_t value) {
      char buffer[9];
      snprintf(buffer, sizeof(buffer), "%08X", value);
      return std::string(buffer);
    };
    for (size_t i = 0; i < MAX_PANIC_STACK_DEPTH; i++) {
      if (panicStack[i].sp == 0) {
        break;
      }
      info += "0x" + toHex(panicStack[i].sp) + ": ";
      for (size_t j = 0; j < 8; j++) {
        info += "0x" + toHex(panicStack[i].spp[j]) + " ";
      }
      info += "\n";
    }

    return info;
  }
}

bool isRebootFromPanic() {
  switch (esp_reset_reason()) {
    case ESP_RST_PANIC:
    case ESP_RST_CPU_LOCKUP:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
    case ESP_RST_BROWNOUT:
      // Watchdog and brownout skip the panic hook, so there is often no
      // panicCaptureMarker. Still dump last logs + reset reason to SD.
      return true;
    default:
      return false;
  }
}

}  // namespace HalSystem

#endif  // AURELIUS_HOST_SIM
