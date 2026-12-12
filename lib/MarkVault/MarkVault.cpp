#include "MarkVault.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace MarkVault {
namespace {

// --- MD5 (RFC 1321), for the shared mark ids ---------------------------------
struct Md5 {
  uint32_t h[4] = {0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u};
  void block(const uint8_t* p) {
    static const uint32_t K[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
        0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
        0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
        0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
        0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
        0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
        0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
        0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
    static const uint8_t R[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
                                  5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20,
                                  4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                                  6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};
    uint32_t m[16];
    for (int i = 0; i < 16; ++i) {
      m[i] = static_cast<uint32_t>(p[i * 4]) | (static_cast<uint32_t>(p[i * 4 + 1]) << 8) |
             (static_cast<uint32_t>(p[i * 4 + 2]) << 16) | (static_cast<uint32_t>(p[i * 4 + 3]) << 24);
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
    for (int i = 0; i < 64; ++i) {
      uint32_t f;
      int g;
      if (i < 16) {
        f = (b & c) | (~b & d);
        g = i;
      } else if (i < 32) {
        f = (d & b) | (~d & c);
        g = (5 * i + 1) % 16;
      } else if (i < 48) {
        f = b ^ c ^ d;
        g = (3 * i + 5) % 16;
      } else {
        f = c ^ (b | ~d);
        g = (7 * i) % 16;
      }
      const uint32_t t = d;
      d = c;
      c = b;
      const uint32_t x = a + f + K[i] + m[g];
      b = b + ((x << R[i]) | (x >> (32 - R[i])));
      a = t;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
  }
};

// One code point at s[i]; advances i. Invalid bytes count as one 1-byte unit.
uint32_t decodeAt(std::string_view s, size_t& i) {
  const auto c = static_cast<uint8_t>(s[i]);
  int len = 1;
  uint32_t cp = c;
  if (c >= 0xF0 && c < 0xF8) {
    len = 4;
    cp = c & 0x07u;
  } else if (c >= 0xE0) {
    len = c < 0xF0 ? 3 : 1;
    cp = c & 0x0Fu;
  } else if (c >= 0xC0) {
    len = 2;
    cp = c & 0x1Fu;
  }
  if (len == 1 || i + static_cast<size_t>(len) > s.size()) {
    i += 1;
    return c;
  }
  for (int k = 1; k < len; ++k) {
    const auto cc = static_cast<uint8_t>(s[i + static_cast<size_t>(k)]);
    if ((cc & 0xC0u) != 0x80u) {
      i += 1;
      return c;
    }
    cp = (cp << 6) | (cc & 0x3Fu);
  }
  i += static_cast<size_t>(len);
  return cp;
}

bool isKotlinWs(const uint32_t cp) {
  return (cp >= 0x09 && cp <= 0x0D) || (cp >= 0x1C && cp <= 0x20) || cp == 0xA0 || cp == 0x1680 ||
         (cp >= 0x2000 && cp <= 0x200A) || cp == 0x2028 || cp == 0x2029 || cp == 0x202F || cp == 0x205F || cp == 0x3000;
}

int64_t pctKey(const double v) { return static_cast<int64_t>(std::floor(roundPct4(v) * 10000.0 + 0.5)); }

MarkLine normalized(const MarkLine& m) {
  MarkLine out = m;
  out.id = trimWs(m.id);
  out.book = normalizeDocId(m.book);
  out.pct = roundPct4(m.pct);
  out.y = roundPct4(m.y);
  out.ch = std::max<int32_t>(0, m.ch);
  out.label = trimWs(m.label);
  out.quote = trimWs(m.quote);
  out.note = trimWs(m.note);
  return out;
}

bool sameContent(const MarkLine& a, const MarkLine& b) {
  return a.book == b.book && pctKey(a.pct) == pctKey(b.pct) && a.ch == b.ch && pctKey(a.y) == pctKey(b.y) &&
         a.label == b.label && a.quote == b.quote && a.note == b.note;
}

void sortMarks(std::vector<MarkLine>& marks) {
  std::sort(marks.begin(), marks.end(), [](const MarkLine& a, const MarkLine& b) {
    if (a.book != b.book) return a.book < b.book;
    return a.id < b.id;
  });
}

std::string encode(const MarkLine& m) {
  JsonDocument doc;
  doc["v"] = GoalVault::kVersion;
  doc["id"] = m.id;
  doc["book"] = m.book;
  doc["pct"] = m.pct;
  doc["ch"] = m.ch;
  doc["y"] = m.y;
  doc["label"] = m.label;
  doc["quote"] = m.quote;
  doc["note"] = m.note;
  doc["deleted"] = m.deleted;
  doc["upd"] = m.upd;
  doc["by"] = m.by;
  doc["n"] = m.n;
  std::string out;
  serializeJson(doc, out);
  return out;
}

std::string markId(const char* kind, std::string_view book, const std::string& payload) {
  std::string in = kind;
  in += '|';
  in += normalizeDocId(book);
  in += '|';
  in += payload;
  return md5Hex(in).substr(0, 16);
}

double fraction(const uint32_t page, const uint32_t pages) {
  return pages == 0 ? 0.0 : static_cast<double>(page) / static_cast<double>(pages);
}

}  // namespace

const char* pathFor(const Kind kind) {
  switch (kind) {
    case Kind::Note:
      return kNotesPath;
    case Kind::Bookmark:
      return kBookmarksPath;
    case Kind::Highlight:
    default:
      return kHighlightsPath;
  }
}

std::string md5Hex(const std::string_view data) {
  Md5 md;
  const auto* p = reinterpret_cast<const uint8_t*>(data.data());
  size_t left = data.size();
  while (left >= 64) {
    md.block(p);
    p += 64;
    left -= 64;
  }
  uint8_t tail[128] = {};
  std::memcpy(tail, p, left);
  tail[left] = 0x80;
  const size_t total = left < 56 ? 64 : 128;
  const uint64_t bits = static_cast<uint64_t>(data.size()) * 8u;
  for (int i = 0; i < 8; ++i) tail[total - 8 + static_cast<size_t>(i)] = static_cast<uint8_t>(bits >> (8 * i));
  md.block(tail);
  if (total == 128) md.block(tail + 64);
  static const char* hex = "0123456789abcdef";
  std::string out;
  out.reserve(32);
  for (const uint32_t word : md.h) {
    for (int i = 0; i < 4; ++i) {
      const auto b = static_cast<uint8_t>(word >> (8 * i));
      out += hex[b >> 4];
      out += hex[b & 0xF];
    }
  }
  return out;
}

std::string trimWs(const std::string_view s) {
  size_t start = 0;
  while (start < s.size()) {
    size_t next = start;
    if (!isKotlinWs(decodeAt(s, next))) break;
    start = next;
  }
  size_t end = s.size();
  while (end > start) {
    size_t back = end - 1;
    while (back > start && (static_cast<uint8_t>(s[back]) & 0xC0u) == 0x80u) --back;
    size_t probe = back;
    const uint32_t cp = decodeAt(s, probe);
    if (probe != end || !isKotlinWs(cp)) break;
    end = back;
  }
  return std::string(s.substr(start, end - start));
}

std::string normalizeDocId(const std::string_view docId) {
  std::string lower = trimWs(docId);
  for (char& c : lower) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  std::string hex;
  for (const char c : lower) {
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')) hex += c;
  }
  return hex.size() == 32 ? hex : lower;
}

double roundPct4(const double value) {
  const double clamped = std::isnan(value) ? 0.0 : std::min(1.0, std::max(0.0, value));
  return std::floor(clamped * 10000.0 + 0.5) / 10000.0;
}

std::string kotlinPct4(const double rounded) {
  const auto k = static_cast<int64_t>(std::floor(roundPct4(rounded) * 10000.0 + 0.5));
  if (k <= 0) return "0.0";
  if (k >= 10000) return "1.0";
  char buf[16];
  if (k < 10) {
    std::snprintf(buf, sizeof(buf), "%d.0E-4", static_cast<int>(k));
    return buf;
  }
  std::snprintf(buf, sizeof(buf), "%04d", static_cast<int>(k));
  std::string digits = buf;
  while (!digits.empty() && digits.back() == '0') digits.pop_back();
  return "0." + digits;
}

std::string trimUtf8(const std::string_view text, const size_t maxBytes) {
  if (text.size() <= maxBytes) return std::string(text);
  size_t i = 0;
  size_t keep = 0;
  while (i < text.size()) {
    size_t next = i;
    decodeAt(text, next);
    if (next > maxBytes) break;
    keep = next;
    i = next;
  }
  return std::string(text.substr(0, keep));
}

size_t utf16Length(const std::string_view s) {
  size_t n = 0;
  size_t i = 0;
  while (i < s.size()) n += decodeAt(s, i) >= 0x10000 ? 2 : 1;
  return n;
}

std::string bookmarkId(const std::string_view book, const int32_t chapterIndex, const double y) {
  return markId("bm", book, std::to_string(chapterIndex) + ":" + kotlinPct4(roundPct4(y)));
}

std::string highlightId(const std::string_view book, const std::string_view quote) {
  return markId("hl", book, trimWs(quote));
}

std::string noteId(const std::string_view book, const std::string_view note, const std::string_view quote) {
  return markId("nt", book, trimWs(note) + "|" + trimWs(quote));
}

std::optional<MarkLine> parseLine(const std::string_view line) {
  if (line.empty() || line.size() > GoalVault::kMaxLine) return std::nullopt;
  JsonDocument doc;
  if (deserializeJson(doc, line.data(), line.size()) != DeserializationError::Ok) return std::nullopt;
  if (!doc.is<JsonObject>()) return std::nullopt;
  const JsonObject o = doc.as<JsonObject>();
  if (!o["id"].is<const char*>() || !o["book"].is<const char*>()) return std::nullopt;
  MarkLine m;
  m.id = o["id"].as<const char*>();
  m.book = o["book"].as<const char*>();
  const auto num = [&](const char* key, double& out) {
    const JsonVariant v = o[key];
    if (v.isNull()) return true;
    if (!v.is<double>()) return false;
    out = v.as<double>();
    return true;
  };
  const auto str = [&](const char* key, std::string& out) {
    const JsonVariant v = o[key];
    if (v.isNull()) return true;
    if (!v.is<const char*>()) return false;
    out = v.as<const char*>();
    return true;
  };
  const auto u64 = [&](const char* key, uint64_t& out) {
    const JsonVariant v = o[key];
    if (v.isNull()) return true;
    if (!v.is<int64_t>() && !v.is<uint64_t>()) return false;
    out = v.is<int64_t>() ? static_cast<uint64_t>(std::max<int64_t>(0, v.as<int64_t>())) : v.as<uint64_t>();
    return true;
  };
  if (!o["v"].isNull() && !o["v"].is<int>()) return std::nullopt;
  if (!o["ch"].isNull()) {
    if (!o["ch"].is<int32_t>()) return std::nullopt;
    m.ch = o["ch"].as<int32_t>();
  }
  if (!o["deleted"].isNull()) {
    if (!o["deleted"].is<bool>()) return std::nullopt;
    m.deleted = o["deleted"].as<bool>();
  }
  if (!num("pct", m.pct) || !num("y", m.y) || !str("label", m.label) || !str("quote", m.quote) ||
      !str("note", m.note) || !str("by", m.by) || !u64("upd", m.upd) || !u64("n", m.n)) {
    return std::nullopt;
  }
  // ArduinoJson may parse at float precision; the vault keeps 4 decimals.
  m.pct = roundPct4(m.pct);
  m.y = roundPct4(m.y);
  return m;
}

std::string formatLine(const MarkLine& mark) {
  MarkLine base = mark;
  base.id = trimWs(mark.id);
  base.book = normalizeDocId(mark.book);
  base.pct = roundPct4(mark.pct);
  base.y = roundPct4(mark.y);
  if (base.id.empty()) return {};
  if (base.deleted) {
    base.label.clear();
    base.quote.clear();
    base.note.clear();
  }
  std::string out = encode(base);
  if (out.size() <= GoalVault::kMaxLine) return out;
  // The app's steps: quote gets the budget, note half, label a third.
  for (size_t budget = 90; budget >= 12; budget -= 16) {
    MarkLine t = base;
    t.label = trimUtf8(base.label, budget / 3);
    t.quote = trimUtf8(base.quote, budget);
    t.note = trimUtf8(base.note, budget / 2);
    out = encode(t);
    if (out.size() <= GoalVault::kMaxLine) return out;
  }
  base.label.clear();
  base.quote.clear();
  base.note.clear();
  out = encode(base);
  return out.size() <= GoalVault::kMaxLine ? out : std::string();
}

std::vector<MarkLine> parse(const std::string_view text, size_t* bad) {
  std::vector<MarkLine> out;
  size_t badCount = 0;
  size_t pos = 0;
  while (pos < text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(pos, end - pos);
    pos = end + 1;
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.remove_suffix(1);
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.remove_prefix(1);
    if (line.empty()) continue;
    if (auto m = parseLine(line)) {
      out.push_back(std::move(*m));
    } else {
      ++badCount;
    }
  }
  if (bad) *bad = badCount;
  return out;
}

std::string text(const std::vector<MarkLine>& marks) {
  std::string out;
  for (const auto& m : marks) {
    const std::string line = formatLine(m);
    if (line.empty()) continue;
    out += line;
    out += '\n';
  }
  return out;
}

MarkLine mergeLine(const MarkLine& local, const MarkLine& remote) {
  bool remoteWins = false;
  if (remote.n != local.n) {
    remoteWins = remote.n > local.n;
  } else if (remote.upd != local.upd) {
    remoteWins = remote.upd > local.upd;
  } else if (remote.deleted != local.deleted) {
    remoteWins = remote.deleted;
  } else if (utf16Length(remote.quote) != utf16Length(local.quote)) {
    remoteWins = utf16Length(remote.quote) > utf16Length(local.quote);
  } else if (utf16Length(remote.note) != utf16Length(local.note)) {
    remoteWins = utf16Length(remote.note) > utf16Length(local.note);
  } else if (utf16Length(remote.label) != utf16Length(local.label)) {
    remoteWins = utf16Length(remote.label) > utf16Length(local.label);
  } else if (remote.by != local.by) {
    remoteWins = remote.by > local.by;
  }
  const MarkLine& winner = remoteWins ? remote : local;
  const MarkLine& loser = remoteWins ? local : remote;
  MarkLine out = winner;
  out.book = normalizeDocId(trimWs(winner.book).empty() ? loser.book : winner.book);
  if (winner.deleted) return out;
  out.pct = roundPct4(winner.pct);
  out.y = roundPct4(winner.y);
  if (winner.ch == 0) out.ch = loser.ch;
  if (trimWs(winner.label).empty()) out.label = loser.label;
  if (trimWs(winner.quote).empty()) out.quote = loser.quote;
  if (trimWs(winner.note).empty()) out.note = loser.note;
  return out;
}

std::vector<MarkLine> merge(const std::vector<MarkLine>& local, const std::vector<MarkLine>& remote) {
  std::vector<MarkLine> out;
  const auto add = [&out](const MarkLine& raw) {
    MarkLine m = normalized(raw);
    if (m.id.empty()) return;
    for (auto& prev : out) {
      if (prev.id == m.id) {
        prev = mergeLine(prev, m);
        return;
      }
    }
    out.push_back(std::move(m));
  };
  for (const auto& m : local) add(m);
  for (const auto& m : remote) add(m);
  sortMarks(out);
  return out;
}

MarkLine fromHighlight(const std::string& book, const std::string_view quote, const double pct, const int32_t spine,
                       const uint32_t chapterPage, const uint32_t chapterPages) {
  MarkLine m;
  m.book = normalizeDocId(book);
  m.quote = trimWs(quote);
  m.id = highlightId(m.book, m.quote);
  m.pct = roundPct4(pct);
  m.ch = std::max<int32_t>(0, spine);
  m.y = roundPct4(fraction(chapterPage, chapterPages));
  return m;
}

MarkLine fromBookmark(const std::string& book, const std::string_view name, const std::string_view summary,
                      const double pct, const int32_t spine, const uint32_t chapterPage, const uint32_t chapterPages) {
  MarkLine m;
  m.book = normalizeDocId(book);
  m.ch = std::max<int32_t>(0, spine);
  m.y = roundPct4(fraction(chapterPage, chapterPages));
  m.id = bookmarkId(m.book, m.ch, m.y);
  m.pct = roundPct4(pct);
  m.label = trimWs(name);
  m.quote = trimWs(summary);
  return m;
}

bool applyOwn(std::vector<MarkLine>& vault, const std::string& book, const std::vector<MarkLine>& current,
              const std::string& by, const uint64_t upd, const Mode mode) {
  const std::string doc = normalizeDocId(book);
  uint64_t maxN = 0;
  for (const auto& v : vault) maxN = std::max(maxN, v.n);
  bool changed = false;
  std::vector<std::string> seen;
  for (const auto& raw : current) {
    MarkLine m = normalized(raw);
    if (m.id.empty()) continue;
    if (std::find(seen.begin(), seen.end(), m.id) != seen.end()) continue;
    seen.push_back(m.id);
    m.book = doc;
    m.deleted = false;
    m.by = by;
    m.upd = upd;
    auto it = std::find_if(vault.begin(), vault.end(), [&](const MarkLine& v) { return trimWs(v.id) == m.id; });
    if (it == vault.end()) {
      m.n = ++maxN;
      vault.push_back(std::move(m));
      changed = true;
      continue;
    }
    // Another device's line (edit or delete) is never overwritten from here:
    // the reader does not read the app's changes back yet.
    if (mode == Mode::Migrate || it->by != by) continue;
    if (!it->deleted && sameContent(normalized(*it), m)) continue;
    m.n = ++maxN;
    *it = std::move(m);
    changed = true;
  }
  if (mode == Mode::Save) {
    for (auto& v : vault) {
      if (v.deleted || v.by != by || normalizeDocId(v.book) != doc) continue;
      if (std::find(seen.begin(), seen.end(), trimWs(v.id)) != seen.end()) continue;
      v.deleted = true;
      v.label.clear();
      v.quote.clear();
      v.note.clear();
      v.upd = upd;
      v.n = ++maxN;
      changed = true;
    }
  }
  if (changed) sortMarks(vault);
  return changed;
}

bool saveOwn(GoalVault::Fs& fs, const Kind kind, const std::string& book, const std::vector<MarkLine>& current,
             const std::string& by, const uint64_t upd, const Mode mode) {
  if (by.empty() || normalizeDocId(book).empty()) return false;
  const std::string path = pathFor(kind);
  GoalVault::recover(fs, path);
  std::string existing;
  if (fs.exists(path) && !fs.read(path, existing, GoalVault::kMaxFile)) return false;
  auto vault = parse(existing);
  if (!applyOwn(vault, book, current, by, upd, mode)) return true;
  const std::string out = text(vault);
  if (out.size() > GoalVault::kMaxFile) return false;
  return GoalVault::saveAtomic(fs, path, out);
}

}  // namespace MarkVault
