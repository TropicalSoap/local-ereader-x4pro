#pragma once

#include <cstddef>
#include <cstdio>

namespace HomeTelemetry {

// Formats the home status strip so every piece of telemetry fits within maxWidth pixels (measured via
// `measure(candidate)`), stepping down from spaced labels (wide separator, "FINISHED", "STREAK") to tighter forms
// before drawTelemetry() would have to truncate with "...". The strip never shows the battery: the header does,
// and a page carries one battery level.
//
// When finished == 0 or streak == 0, the canonical spaced form already fits
// on a 480 px screen and stays untouched.
template <typename MeasureFn>
void formatHome(char* buf, size_t n, int books, int finished, int streak, int maxWidth, MeasureFn&& measure) {
  if (!buf || n == 0) return;
  buf[0] = '\0';

  if (books <= 0 && finished <= 0 && streak <= 0) {
    std::snprintf(buf, n, "NO BOOKS");
    return;
  }

  auto fits = [&](const char* candidate) { return maxWidth <= 0 || measure(candidate) <= maxWidth; };

  char trial[96];
  const char* bookPlural = books == 1 ? "" : "S";

  auto tryFmt = [&](const char* sep, const char* bookWord, const char* doneWord, bool streakWord) -> bool {
    char bPart[28] = "";
    char dPart[28] = "";
    char sPart[28] = "";
    if (books > 0) {
      if (bookWord)
        std::snprintf(bPart, sizeof(bPart), "%d %s", books, bookWord);
      else
        std::snprintf(bPart, sizeof(bPart), "%d BOOK%s", books, bookPlural);
    }
    if (finished > 0) std::snprintf(dPart, sizeof(dPart), "%s%d %s", bPart[0] ? sep : "", finished, doneWord);
    if (streak > 0) {
      const bool lead = bPart[0] || dPart[0];
      if (streakWord)
        std::snprintf(sPart, sizeof(sPart), "%sSTREAK %dD", lead ? sep : "", streak);
      else
        std::snprintf(sPart, sizeof(sPart), "%s%dD", lead ? sep : "", streak);
    }
    std::snprintf(trial, sizeof(trial), "%s%s%s", bPart, dPart, sPart);
    if (fits(trial)) {
      std::snprintf(buf, n, "%s", trial);
      return true;
    }
    return false;
  };

  if (tryFmt("  //  ", nullptr, "FINISHED", true)) return;
  if (tryFmt(" // ", nullptr, "FINISHED", true)) return;
  if (tryFmt(" // ", nullptr, "FINISHED", false)) return;
  if (tryFmt(" // ", nullptr, "DONE", true)) return;
  if (tryFmt(" // ", nullptr, "DONE", false)) return;
  if (tryFmt(" // ", "BKS", "DONE", false)) return;

  char bPart[24] = "";
  char dPart[24] = "";
  char sPart[24] = "";
  if (books > 0) std::snprintf(bPart, sizeof(bPart), "%d BKS", books);
  if (finished > 0) std::snprintf(dPart, sizeof(dPart), "%s%d DONE", bPart[0] ? " // " : "", finished);
  if (streak > 0) std::snprintf(sPart, sizeof(sPart), "%s%dD", (bPart[0] || dPart[0]) ? " // " : "", streak);
  std::snprintf(trial, sizeof(trial), "%s%s%s", bPart, dPart, sPart);
  std::snprintf(buf, n, "%s", trial);
}

template <typename MeasureFn>
void formatLibrary(char* buf, size_t n, int books, int finished, int maxWidth, MeasureFn&& measure) {
  if (!buf || n == 0) return;
  buf[0] = '\0';

  if (books <= 0) {
    std::snprintf(buf, n, "NO BOOKS");
    return;
  }

  auto fits = [&](const char* candidate) { return maxWidth <= 0 || measure(candidate) <= maxWidth; };

  char trial[96];
  const char* bookPlural = books == 1 ? "" : "S";

  auto tryFmt = [&](const char* sep, const char* bookWord, const char* doneWord) -> bool {
    char dPart[28] = "";
    if (finished > 0) std::snprintf(dPart, sizeof(dPart), "%s%d %s", sep, finished, doneWord);
    if (bookWord)
      std::snprintf(trial, sizeof(trial), "%d %s%s", books, bookWord, dPart);
    else
      std::snprintf(trial, sizeof(trial), "%d BOOK%s%s", books, bookPlural, dPart);
    if (fits(trial)) {
      std::snprintf(buf, n, "%s", trial);
      return true;
    }
    return false;
  };

  if (tryFmt("  //  ", nullptr, "FINISHED")) return;
  if (tryFmt(" // ", nullptr, "FINISHED")) return;
  if (tryFmt(" // ", nullptr, "DONE")) return;
  if (tryFmt(" // ", "BKS", "DONE")) return;
  std::snprintf(buf, n, "%s", trial);
}

}  // namespace HomeTelemetry
