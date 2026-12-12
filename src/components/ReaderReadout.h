#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

// Centre text of the Aurelius reader foot band, in the shared Aurelius
// vocabulary (docs/SYNC_PLAN.md, "Ch X of N · NN% · ~Nm left"; the percent
// already sits on the right of the band). HUD labels are capitals on the X4.
//
// The longest form that fits the room between the battery and the percent wins:
//   "CH 3 OF 12 · 4/20 · ~95M LEFT"
//   "CH 3 OF 12 · ~95M LEFT"
//   "CH 3 OF 12 · 4/20"
//   "CH 3 OF 12"
// Without a chapter: "4/20 · ~95M LEFT", "4/20", "~95M LEFT" or "".
namespace ReaderReadout {

// 250 words a minute at about 5 characters a word (docs/SYNC_PLAN.md).
constexpr uint32_t kCharsPerMinute = 1250;
// Visible characters per chapter-file byte until the open chapter calibrates it
// (markup makes a chapter file larger than its text).
constexpr float kDefaultCharsPerByte = 0.7f;
// Calibrate only once this much of the chapter has been read: earlier pages
// give a noisy ratio.
constexpr uint32_t kMinCalibrationChars = 2000;
constexpr float kMinCharsPerByte = 0.2f;
constexpr float kMaxCharsPerByte = 1.5f;

// Whole minutes for chars at kCharsPerMinute, rounded up: at least 1 when
// anything is left, 0 when nothing is.
inline uint32_t minutesForChars(uint64_t chars) {
  if (chars == 0) return 0;
  return static_cast<uint32_t>((chars + kCharsPerMinute - 1) / kCharsPerMinute);
}

// Characters per byte measured from the open chapter: the current page starts
// pageOffsetChars visible characters in, which is chapterFraction of a
// chapterBytes-byte file. Returns fallback when there is too little to go on.
inline float calibrateCharsPerByte(uint32_t pageOffsetChars, float chapterFraction, size_t chapterBytes,
                                   float fallback) {
  if (pageOffsetChars < kMinCalibrationChars || chapterBytes == 0 || !(chapterFraction > 0.0f) ||
      chapterFraction > 1.0f) {
    return fallback;
  }
  const float ratio = static_cast<float>(pageOffsetChars) / (chapterFraction * static_cast<float>(chapterBytes));
  if (!(ratio >= kMinCharsPerByte) || ratio > kMaxCharsPerByte) return fallback;
  return ratio;
}

// Visible characters left in the book from progress (0..1) and its file size.
inline uint64_t bookCharsLeft(float progress01, size_t bookBytes, float charsPerByte) {
  if (bookBytes == 0 || !(charsPerByte > 0.0f) || !(progress01 < 1.0f)) return 0;
  const float left = progress01 > 0.0f ? 1.0f - progress01 : 1.0f;
  return static_cast<uint64_t>(left * static_cast<float>(bookBytes) * charsPerByte + 0.5f);
}

// Fits the readout into maxWidth pixels; width(const char*) measures a string
// in the band's font. minutesLeft <= 0 hides the time. Writes "" when nothing fits.
template <typename Width>
void formatFootCenter(char* buf, size_t n, int chapter, int chapterCount, int page, int pageCount, bool showPages,
                      int minutesLeft, int maxWidth, Width&& width) {
  if (buf == nullptr || n == 0) return;
  buf[0] = '\0';
  const int pages = pageCount > 0 ? pageCount : page;
  char parts[3][24] = {"", "", ""};  // chapter, page, time
  if (chapterCount > 0 && chapter >= 1 && chapter <= chapterCount) {
    std::snprintf(parts[0], sizeof(parts[0]), "CH %d OF %d", chapter, chapterCount);
  }
  if (showPages && page > 0) std::snprintf(parts[1], sizeof(parts[1]), "%d/%d", page, pages);
  if (minutesLeft > 0) std::snprintf(parts[2], sizeof(parts[2]), "~%dM LEFT", minutesLeft);

  // Bit 0 chapter, bit 1 page, bit 2 time; longest first.
  constexpr unsigned kForms[] = {0b111, 0b101, 0b011, 0b001, 0b110, 0b010, 0b100};
  char cand[80];
  for (const unsigned form : kForms) {
    bool complete = true;
    for (int i = 0; i < 3; ++i) {
      if ((form & (1u << i)) && parts[i][0] == '\0') complete = false;
    }
    if (!complete) continue;
    size_t len = 0;
    cand[0] = '\0';
    for (int i = 0; i < 3; ++i) {
      if (!(form & (1u << i))) continue;
      const int w = len == 0 ? std::snprintf(cand, sizeof(cand), "%s", parts[i])
                             : std::snprintf(cand + len, sizeof(cand) - len, " \xC2\xB7 %s", parts[i]);
      if (w > 0) len += static_cast<size_t>(w);
    }
    if (width(cand) > maxWidth) continue;
    std::snprintf(buf, n, "%s", cand);
    return;
  }
}

// Pixels the centred readout may use: twice the distance from the screen's
// centre to the nearer of the left group's end and the right group's start,
// minus a gap on each side. Never negative.
inline int centerRoom(int screenWidth, int leftEnd, int rightStart, int gap) {
  const int mid = screenWidth / 2;
  int half = mid - leftEnd;
  if (rightStart - mid < half) half = rightStart - mid;
  const int room = 2 * (half - gap);
  return room > 0 ? room : 0;
}

}  // namespace ReaderReadout
