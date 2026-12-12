#include "SleepTrace.h"

#include <HalStorage.h>
#include <Logging.h>

#include <cstring>

namespace {
constexpr char kTracePath[] = "/.crosspoint/sleep_trace.txt";
constexpr size_t kMaxTraceBytes = 48 * 1024;
constexpr size_t kDumpTailBytes = 2048;
}  // namespace

void sleepTraceLine(const char* line) {
  if (!line) return;
  LOG_INF("SLP", "%s", line);

  if (!Storage.ready()) return;
  Storage.ensureDirectoryExists("/.crosspoint");

  HalFile existing = Storage.open(kTracePath, O_RDONLY);
  const bool rotate = existing && existing.fileSize() > kMaxTraceBytes;
  if (existing) existing.close();
  if (rotate) {
    Storage.remove(kTracePath);
  }

  HalFile file = Storage.open(kTracePath, O_WRITE | O_CREAT | O_APPEND);
  if (!file) return;
  file.println(line);
  file.close();
}

void sleepTraceDumpRecent() {
  if (!Storage.ready()) {
    LOG_INF("SLP", "diary skipped (storage not ready)");
    return;
  }

  HalFile file = Storage.open(kTracePath, O_RDONLY);
  if (!file) {
    LOG_INF("SLP", "diary missing");
    return;
  }

  const size_t size = file.fileSize();
  if (size == 0) {
    file.close();
    LOG_INF("SLP", "diary empty");
    return;
  }

  const size_t start = size > kDumpTailBytes ? size - kDumpTailBytes : 0;
  if (start) file.seek(start);

  logSerialBeginDump();
  LOG_INF("SLP", "--- diary tail ---");
  char line[192];
  size_t lineLen = 0;
  bool skipPartialFirst = (start > 0);
  size_t remaining = size - start;
  while (remaining > 0) {
    char chunk[128];
    const size_t want = remaining < sizeof(chunk) ? remaining : sizeof(chunk);
    const int n = file.read(chunk, want);
    if (n <= 0) break;
    remaining -= static_cast<size_t>(n);
    for (int i = 0; i < n; ++i) {
      if (chunk[i] == '\n') {
        if (skipPartialFirst) {
          skipPartialFirst = false;
          lineLen = 0;
          continue;
        }
        if (lineLen > 0 && line[lineLen - 1] == '\r') --lineLen;
        line[lineLen] = '\0';
        if (lineLen > 0) LOG_INF("SLP", "%s", line);
        lineLen = 0;
      } else if (!skipPartialFirst && lineLen + 1 < sizeof(line)) {
        line[lineLen++] = chunk[i];
      }
    }
  }
  if (!skipPartialFirst && lineLen > 0) {
    if (line[lineLen - 1] == '\r') --lineLen;
    line[lineLen] = '\0';
    if (lineLen > 0) LOG_INF("SLP", "%s", line);
  }
  file.close();
  LOG_INF("SLP", "--- diary end ---");
  logSerialEndDump();
}
