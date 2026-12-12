#pragma once

#include <string>

// Pure parts of a crash-safe book move (see BookMove.h), kept free of SD and
// store dependencies so host tests can check them.
namespace BookMovePlan {

// What a move is about to do, written to the card before the first rename.
struct Journal {
  std::string src;
  std::string dst;
  std::string oldCache;  // empty when the book had no cache folder
  std::string newCache;
};

constexpr const char* kMagic = "aurelius-book-move 1";
constexpr const char* kEnd = "end";

// Five newline-terminated lines between a magic line and an end line. A journal
// cut short by a power loss lacks the end line and decodes as invalid.
inline std::string encode(const Journal& j) {
  std::string out;
  out.reserve(64 + j.src.size() + j.dst.size() + j.oldCache.size() + j.newCache.size());
  out += kMagic;
  out += '\n';
  for (const std::string* line : {&j.src, &j.dst, &j.oldCache, &j.newCache}) {
    out += *line;
    out += '\n';
  }
  out += kEnd;
  out += '\n';
  return out;
}

inline bool decode(const std::string& text, Journal& out) {
  std::string lines[6];
  size_t start = 0;
  for (auto& line : lines) {
    const size_t nl = text.find('\n', start);
    if (nl == std::string::npos) return false;
    line = text.substr(start, nl - start);
    start = nl + 1;
  }
  if (lines[0] != kMagic || lines[5] != kEnd) return false;
  if (lines[1].empty() || lines[2].empty() || lines[1] == lines[2]) return false;
  // A cache pair is either both present or both empty.
  if (lines[3].empty() != lines[4].empty()) return false;
  out = {lines[1], lines[2], lines[3], lines[4]};
  return true;
}

// The card as found on boot with a journal left behind.
struct CardState {
  bool bookAtSrc = false;
  bool bookAtDst = false;
  bool oldCacheThere = false;
  bool newCacheThere = false;
};

struct Plan {
  bool bookMoved = false;           // the book rename happened: finish the rest
  bool renameCacheForward = false;  // cache still under the old name: move it
  bool renameCacheBack = false;     // book never moved but its cache did: undo
};

inline Plan plan(const CardState& s) {
  Plan p;
  p.bookMoved = s.bookAtDst && !s.bookAtSrc;
  if (p.bookMoved) {
    p.renameCacheForward = s.oldCacheThere && !s.newCacheThere;
  } else if (s.bookAtSrc && !s.bookAtDst) {
    p.renameCacheBack = s.newCacheThere && !s.oldCacheThere;
  }
  return p;
}

// Put the cache folder `from` at `to` without ever deleting a cache that is
// already at `to` before the new one is safely in place. An existing `to` is
// renamed aside to `to + ".old"` first and removed only after the rename of
// `from` succeeds; on failure it is renamed back. Fs needs exists(path),
// rename(from, to) and removeDir(path), each taking a std::string.
template <class Fs>
bool installCache(Fs& fs, const std::string& from, const std::string& to) {
  const std::string aside = to + ".old";
  bool movedAside = false;
  if (fs.exists(to)) {
    if (fs.exists(aside)) fs.removeDir(aside);  // leftover from an earlier power cut
    if (!fs.rename(to, aside)) return false;    // destination cache left untouched
    movedAside = true;
  }
  if (!fs.rename(from, to)) {
    if (movedAside) fs.rename(aside, to);  // roll back
    return false;
  }
  if (movedAside) fs.removeDir(aside);
  return true;
}

// Boot recovery for a cut inside installCache(): once the real cache is at
// `to`, drop the aside copy; if `to` is missing, put the aside copy back.
template <class Fs>
void settleAsideCache(Fs& fs, const std::string& to) {
  const std::string aside = to + ".old";
  if (!fs.exists(aside)) return;
  if (fs.exists(to)) {
    fs.removeDir(aside);
  } else {
    fs.rename(aside, to);
  }
}

}  // namespace BookMovePlan
