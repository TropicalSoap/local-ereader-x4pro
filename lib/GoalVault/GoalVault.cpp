#include "GoalVault.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>

namespace GoalVault {
namespace {

constexpr double kPctEpsilon = 1e-6;

double round4(double p) { return std::round(p * 10000.0) / 10000.0; }

bool validBy(const std::string& by) { return !by.empty() && by.size() <= 32; }

bool finishLine(const JsonDocument& doc, std::string& out) {
  std::string json;
  serializeJson(doc, json);
  if (json.size() > kMaxLine) return false;
  out = std::move(json);
  return true;
}

bool openLine(std::string_view line, JsonDocument& doc) {
  if (line.empty() || line.size() > kMaxLine) return false;
  if (deserializeJson(doc, line.data(), line.size()) != DeserializationError::Ok) return false;
  return doc.is<JsonObject>() && doc["v"].is<int>() && doc["v"].as<int>() == kVersion;
}

template <typename T, typename Parse>
std::vector<T> parseText(std::string_view text, size_t* bad, Parse parse) {
  std::vector<T> out;
  size_t badCount = 0;
  size_t pos = 0;
  while (pos < text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(pos, end - pos);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (!line.empty()) {
      if (auto rec = parse(line)) {
        out.push_back(std::move(*rec));
      } else {
        ++badCount;
      }
    }
    pos = end + 1;
  }
  if (bad) *bad = badCount;
  return out;
}

}  // namespace

std::optional<int64_t> epochDayFromYmd(uint32_t ymd) {
  const int y = static_cast<int>(ymd / 10000);
  const unsigned m = (ymd / 100) % 100;
  const unsigned d = ymd % 100;
  if (y < 1970 || y > 9999 || m < 1 || m > 12 || d < 1) return std::nullopt;
  static const unsigned kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
  if (d > kDays[m - 1] + ((m == 2 && leap) ? 1u : 0u)) return std::nullopt;
  // Howard Hinnant's days_from_civil.
  const int yy = y - (m <= 2 ? 1 : 0);
  const int era = yy / 400;
  const unsigned yoe = static_cast<unsigned>(yy - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) - 719468;
}

bool isDocId(std::string_view s) {
  if (s.size() != 32) return false;
  return std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

std::optional<DayLine> parseDayLine(std::string_view line) {
  JsonDocument doc;
  if (!openLine(line, doc)) return std::nullopt;
  if (!doc["day"].is<int64_t>() || !doc["by"].is<const char*>()) return std::nullopt;
  DayLine d;
  d.day = doc["day"].as<int64_t>();
  d.by = doc["by"].as<const char*>();
  d.pages = doc["pages"] | 0;
  d.done = doc["done"] | false;
  d.upd = doc["upd"] | static_cast<uint64_t>(0);
  d.n = doc["n"] | static_cast<uint64_t>(0);
  if (d.day < 0 || !validBy(d.by)) return std::nullopt;
  if (d.pages < 0) d.pages = 0;
  return d;
}

bool formatDayLine(const DayLine& d, std::string& out) {
  if (d.day < 0 || !validBy(d.by)) return false;
  JsonDocument doc;
  doc["v"] = kVersion;
  doc["day"] = d.day;
  doc["by"] = d.by;
  doc["pages"] = d.pages < 0 ? 0 : d.pages;
  doc["done"] = d.done;
  doc["upd"] = d.upd;
  doc["n"] = d.n;
  return finishLine(doc, out);
}

std::optional<ChunkLine> parseChunkLine(std::string_view line) {
  JsonDocument doc;
  if (!openLine(line, doc)) return std::nullopt;
  if (!doc["id"].is<const char*>() || !doc["day"].is<int64_t>() || !doc["startPct"].is<double>() ||
      !doc["targetPct"].is<double>()) {
    return std::nullopt;
  }
  ChunkLine c;
  c.id = doc["id"].as<const char*>();
  c.day = doc["day"].as<int64_t>();
  c.startPct = doc["startPct"].as<double>();
  c.targetPct = doc["targetPct"].as<double>();
  c.pages = doc["pages"] | 0;
  c.chars = doc["chars"] | 0;
  c.remDays = doc["remDays"] | 0;
  c.done = doc["done"] | false;
  c.keep = doc["keep"] | false;
  c.upd = doc["upd"] | static_cast<uint64_t>(0);
  c.by = doc["by"] | "";
  c.n = doc["n"] | static_cast<uint64_t>(0);
  if (!isDocId(c.id) || c.day < 0 || !std::isfinite(c.startPct) || !std::isfinite(c.targetPct) || c.startPct < 0 ||
      c.startPct > 1 || c.targetPct < 0 || c.targetPct > 1 || c.by.size() > 32) {
    return std::nullopt;
  }
  return c;
}

bool formatChunkLine(const ChunkLine& c, std::string& out) {
  if (!isDocId(c.id) || c.day < 0 || !(c.startPct >= 0 && c.startPct <= 1) || !(c.targetPct >= 0 && c.targetPct <= 1) ||
      c.by.size() > 32) {
    return false;
  }
  JsonDocument doc;
  doc["v"] = kVersion;
  doc["id"] = c.id;
  doc["day"] = c.day;
  doc["startPct"] = round4(c.startPct);
  doc["targetPct"] = round4(c.targetPct);
  doc["pages"] = c.pages;
  doc["chars"] = c.chars;
  doc["remDays"] = c.remDays;
  doc["done"] = c.done;
  doc["keep"] = c.keep;
  doc["upd"] = c.upd;
  doc["by"] = c.by;
  doc["n"] = c.n;
  return finishLine(doc, out);
}

std::vector<DayLine> parseDays(std::string_view text, size_t* bad) {
  return parseText<DayLine>(text, bad, parseDayLine);
}
std::vector<ChunkLine> parseChunks(std::string_view text, size_t* bad) {
  return parseText<ChunkLine>(text, bad, parseChunkLine);
}

std::string daysText(const std::vector<DayLine>& days) {
  std::string out, line;
  for (const auto& d : days) {
    if (!formatDayLine(d, line)) continue;
    out += line;
    out += '\n';
  }
  return out;
}

std::string chunksText(const std::vector<ChunkLine>& chunks) {
  std::string out, line;
  for (const auto& c : chunks) {
    if (!formatChunkLine(c, line)) continue;
    out += line;
    out += '\n';
  }
  return out;
}

std::vector<DayLine> mergeDays(const std::vector<DayLine>& local, const std::vector<DayLine>& remote) {
  std::map<std::pair<int64_t, std::string>, DayLine> byKey;
  auto take = [&byKey](const DayLine& line) {
    DayLine norm = line;
    if (norm.pages < 0) norm.pages = 0;
    const auto key = std::make_pair(norm.day, norm.by);
    auto it = byKey.find(key);
    if (it == byKey.end()) {
      byKey.emplace(key, norm);
      return;
    }
    const DayLine& prev = it->second;
    const bool newer = norm.n != prev.n ? norm.n > prev.n : norm.upd >= prev.upd;
    DayLine winner = newer ? norm : prev;
    winner.pages = std::max(prev.pages, norm.pages);
    winner.done = prev.done || norm.done;
    it->second = winner;
  };
  for (const auto& d : local) take(d);
  for (const auto& d : remote) take(d);
  std::vector<DayLine> out;
  out.reserve(byKey.size());
  for (auto& [key, d] : byKey) out.push_back(std::move(d));
  return out;  // std::map order: day, then by
}

namespace {
ChunkLine mergeChunk(const ChunkLine& local, const ChunkLine& remote) {
  const double earliest = std::min(local.startPct, remote.startPct);
  const ChunkLine* plan = &local;
  if (local.remDays != remote.remDays && local.n != remote.n) {
    plan = remote.n > local.n ? &remote : &local;
  } else if (local.remDays != remote.remDays && local.upd != remote.upd) {
    plan = remote.upd > local.upd ? &remote : &local;
  } else if (std::fabs(local.startPct - remote.startPct) > kPctEpsilon) {
    plan = local.startPct < remote.startPct ? &local : &remote;
  } else if (remote.n != local.n) {
    plan = remote.n > local.n ? &remote : &local;
  } else if (remote.upd != local.upd) {
    plan = remote.upd > local.upd ? &remote : &local;
  } else if (remote.targetPct != local.targetPct) {
    plan = remote.targetPct > local.targetPct ? &remote : &local;
  }
  ChunkLine out = *plan;
  out.id = local.id;
  out.day = local.day;
  out.startPct = round4(earliest);
  out.targetPct = round4(std::max(earliest, plan->targetPct));
  out.done = local.done || remote.done;
  out.keep = local.keep || remote.keep;
  out.upd = std::max(local.upd, remote.upd);
  out.n = std::max(local.n, remote.n);
  return out;
}
}  // namespace

std::vector<ChunkLine> mergeChunks(const std::vector<ChunkLine>& local, const std::vector<ChunkLine>& remote) {
  std::map<std::pair<int64_t, std::string>, ChunkLine> byKey;  // (day, id): the sort order too
  auto take = [&byKey](const ChunkLine& c) {
    if (!isDocId(c.id)) return;
    const auto key = std::make_pair(c.day, c.id);
    auto it = byKey.find(key);
    if (it == byKey.end()) {
      byKey.emplace(key, c);
    } else {
      it->second = mergeChunk(it->second, c);
    }
  };
  for (const auto& c : local) take(c);
  for (const auto& c : remote) take(c);
  std::vector<ChunkLine> out;
  out.reserve(byKey.size());
  for (auto& [key, c] : byKey) out.push_back(std::move(c));
  if (out.size() > kMaxChunks) out.erase(out.begin(), out.end() - static_cast<std::ptrdiff_t>(kMaxChunks));
  return out;
}

std::vector<DayLine> daysFromLog(const std::vector<std::pair<uint32_t, uint32_t>>& ymdPages, const std::string& by,
                                 uint64_t n) {
  std::vector<DayLine> out;
  for (const auto& [ymd, pages] : ymdPages) {
    const auto day = epochDayFromYmd(ymd);
    if (!day || pages == 0) continue;
    DayLine d;
    d.day = *day;
    d.by = by;
    d.pages = pages > 0x7FFFFFFFu ? 0x7FFFFFFF : static_cast<int32_t>(pages);
    d.done = true;
    d.n = n;
    out.push_back(std::move(d));
  }
  return mergeDays(out, {});
}

int streak(const std::vector<DayLine>& days, int64_t today) {
  std::set<int64_t> done;
  for (const auto& d : days) {
    if (d.done) done.insert(d.day);
  }
  int64_t day = done.count(today) ? today : today - 1;
  int run = 0;
  while (done.count(day)) {
    ++run;
    --day;
  }
  return run;
}

std::string parentDir(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  if (slash == std::string::npos || slash == 0) return {};
  return path.substr(0, slash);
}

bool saveAtomic(Fs& fs, const std::string& path, std::string_view data) {
  const std::string tmp = path + ".tmp";
  const std::string bak = path + ".bak";
  fs.remove(tmp);
  std::string check;
  if (!fs.write(tmp, data) || !fs.read(tmp, check, data.size()) || check != data) {
    fs.remove(tmp);
    return false;
  }
  if (fs.exists(path)) {
    fs.remove(bak);
    if (!fs.rename(path, bak)) {
      fs.remove(tmp);
      return false;  // live file untouched
    }
  }
  if (!fs.rename(tmp, path)) {
    fs.rename(bak, path);  // roll back to the previous copy
    fs.remove(tmp);
    return false;
  }
  fs.remove(bak);
  return true;
}

void recover(Fs& fs, const std::string& path) {
  const std::string tmp = path + ".tmp";
  const std::string bak = path + ".bak";
  if (fs.exists(tmp)) fs.remove(tmp);
  if (fs.exists(path)) {
    if (fs.exists(bak)) fs.remove(bak);  // cut after the final rename: the live file is the new copy
    return;
  }
  if (fs.exists(bak)) fs.rename(bak, path);
}

bool saveOwnDays(Fs& fs, const std::vector<DayLine>& own) {
  recover(fs, kDaysPath);
  std::string text;
  std::vector<DayLine> current;
  if (fs.exists(kDaysPath)) {
    if (!fs.read(kDaysPath, text, kMaxFile)) return false;  // oversized or unreadable: leave it alone
    current = parseDays(text);
  }
  const std::string next = daysText(mergeDays(current, own));
  if (next == text) return true;
  return saveAtomic(fs, kDaysPath, next);
}

double chunkTargetPct(double startPct, uint32_t pages, uint32_t pagesLeftAtStart) {
  const double start = std::clamp(std::isfinite(startPct) ? startPct : 0.0, 0.0, 1.0);
  if (pagesLeftAtStart == 0 || pages >= pagesLeftAtStart) return 1.0;
  return round4(std::min(1.0, start + (1.0 - start) * static_cast<double>(pages) / pagesLeftAtStart));
}

ChunkLine makeChunk(const std::string& id, int64_t day, double startPct, uint32_t pages, uint32_t pagesLeftAtStart,
                    int32_t remDays, bool done, bool keep) {
  ChunkLine c;
  c.id = id;
  c.day = day;
  c.startPct = round4(std::clamp(std::isfinite(startPct) ? startPct : 0.0, 0.0, 1.0));
  c.targetPct = std::max(c.startPct, chunkTargetPct(startPct, pages, pagesLeftAtStart));
  c.pages = pages > 2000000u ? 2000000 : static_cast<int32_t>(pages);
  c.chars = c.pages * static_cast<int32_t>(kCharsPerPage);
  c.remDays = remDays < 1 ? 1 : remDays;
  c.done = done;
  c.keep = keep;
  return c;
}

bool saveChunks(Fs& fs, const std::vector<ChunkLine>& lines) {
  recover(fs, kChunksPath);
  std::string text;
  std::vector<ChunkLine> current;
  if (fs.exists(kChunksPath)) {
    if (!fs.read(kChunksPath, text, kMaxFile)) return false;  // oversized or unreadable: leave it alone
    current = parseChunks(text);
  }
  const std::string next = chunksText(mergeChunks(current, lines));
  if (next == text) return true;
  return saveAtomic(fs, kChunksPath, next);
}

}  // namespace GoalVault
