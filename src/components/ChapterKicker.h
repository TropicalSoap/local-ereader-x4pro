#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>

// Pure helpers for the Aurelius reader head band: the chapter title on the
// left ("kicker") and the book title on the right share one 56 px line.
namespace ChapterKicker {

struct Utf8Pair {
  unsigned char lead;
  unsigned char trail;
};

// Upper-cases the two-byte Latin letters the HUD font can draw: à..þ (not ÷),
// ÿ, ł, œ, š, ž. Everything else (ß, other scripts) is returned unchanged.
inline Utf8Pair upperLatin(unsigned char lead, unsigned char trail) {
  if (lead == 0xC3) {
    if (trail >= 0xA0 && trail <= 0xBE && trail != 0xB7) return {0xC3, static_cast<unsigned char>(trail - 0x20)};
    if (trail == 0xBF) return {0xC5, 0xB8};  // ÿ -> Ÿ
  } else if (lead == 0xC5) {
    if (trail == 0x82 || trail == 0x93 || trail == 0xA1 || trail == 0xBE)
      return {0xC5, static_cast<unsigned char>(trail - 1)};  // ł œ š ž
  }
  return {lead, trail};
}

// Copies a TOC title into `dst` the way the HUD shows it: runs of whitespace
// (books often put newlines or tabs in nav labels) become one space, the ends
// are trimmed, and ASCII letters are upper-cased to match the HUD's other
// kickers, as are the accented Latin letters the HUD font carries. Other
// UTF-8 passes through untouched.
// Returns the length written.
inline size_t normalize(const char* src, char* dst, size_t dstN) {
  if (dst == nullptr || dstN == 0) return 0;
  dst[0] = '\0';
  if (src == nullptr) return 0;
  size_t out = 0;
  bool pendingSpace = false;
  for (const unsigned char* p = reinterpret_cast<const unsigned char*>(src); *p; ++p) {
    const unsigned char c = *p;
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v') {
      pendingSpace = out > 0;
      continue;
    }
    if (pendingSpace) {
      if (out + 1 >= dstN) break;
      dst[out++] = ' ';
      pendingSpace = false;
    }
    if ((c == 0xC3 || c == 0xC5) && (p[1] & 0xC0) == 0x80) {
      if (out + 2 >= dstN) break;
      const auto up = upperLatin(c, p[1]);
      dst[out++] = static_cast<char>(up.lead);
      dst[out++] = static_cast<char>(up.trail);
      ++p;
      continue;
    }
    if (out + 1 >= dstN) break;
    dst[out++] = static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
  }
  // A cut mid-sequence would leave a broken UTF-8 tail: drop it.
  size_t lead = out;
  while (lead > 0 && (static_cast<unsigned char>(dst[lead - 1]) & 0xC0) == 0x80) --lead;
  if (lead > 0 && (static_cast<unsigned char>(dst[lead - 1]) & 0x80)) {
    const unsigned char b = static_cast<unsigned char>(dst[lead - 1]);
    const size_t need = (b & 0xE0) == 0xC0 ? 2 : (b & 0xF0) == 0xE0 ? 3 : (b & 0xF8) == 0xF0 ? 4 : 1;
    if (out - (lead - 1) < need) out = lead - 1;
  }
  dst[out] = '\0';
  return out;
}

struct Split {
  int leftMax;  // width the chapter kicker may use
  int bookMax;  // width the book title may use; 0 hides it
};

// Shares `avail` px between the chapter kicker (natural width `leftW`) and the
// book title (natural width `bookW`), with `gap` px between them. The chapter
// is what changes as you read, so it wins: the book title never takes more
// than `bookCapMax` px, is cut to whatever the whole chapter leaves, and is
// dropped when that is under `minBook` px (a stub like "Alice's ..." says
// nothing). Then the chapter has the whole line.
inline Split split(int avail, int leftW, int bookW, int gap, int minBook, int bookCapMax) {
  avail = std::max(0, avail);
  if (bookW <= 0) return {avail, 0};
  const int bookCap = std::min({bookW, bookCapMax, avail});
  if (leftW + gap + bookCap <= avail) return {leftW, bookCap};
  const int rest = avail - gap - leftW;
  if (rest >= minBook) return {leftW, rest};
  return {avail, 0};
}

}  // namespace ChapterKicker
