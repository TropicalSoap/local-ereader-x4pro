#include "SyncVault.h"

#include <ArduinoJson.h>

#include <cmath>
#include <cstdio>

namespace SyncVault {
namespace {

bool validSpot(const Spot& s) {
  if (!(isDocId(s.id) && std::isfinite(s.pct) && s.pct >= 0.0 && s.pct <= 1.0 && !s.by.empty() && s.by.size() <= 32 &&
        s.progress.size() <= 256 && s.spine >= 0 && s.page >= 0 && s.pageCount >= 0)) {
    return false;
  }
  for (const auto& l : s.otherLoc) {
    if (l.k.empty() || l.k.size() > 16 || l.x.size() > kMaxLocX) return false;
  }
  return true;
}

// N from "/body/DocFragment[N]", or 0.
int docFragment(std::string_view x) {
  constexpr std::string_view tag = "/body/DocFragment[";
  if (x.substr(0, tag.size()) != tag) return 0;
  int n = 0;
  for (size_t i = tag.size(); i < x.size() && x[i] != ']'; ++i) {
    if (x[i] < '0' || x[i] > '9' || n > 100000) return 0;
    n = n * 10 + (x[i] - '0');
  }
  return n;
}

// Carries over loc kinds the new spot doesn't set, so a rewrite never drops them.
void keepOtherLoc(Spot& into, const Spot& old) {
  for (const auto& l : old.otherLoc) {
    bool have = false;
    for (const auto& m : into.otherLoc) have = have || m.k == l.k;
    if (!have) into.otherLoc.push_back(l);
  }
}

}  // namespace

static int parsePIndex(std::string_view x, size_t at) {  // digits of "p[<digits>]" at `at`, else 0
  if (x.substr(at, 2) != "p[") return 0;
  int v = 0;
  size_t i = at + 2;
  for (; i < x.size() && x[i] >= '0' && x[i] <= '9' && v < 100000; ++i) v = v * 10 + (x[i] - '0');
  return (i < x.size() && x[i] == ']' && i > at + 2) ? v : 0;
}

std::string trimXPointer(std::string_view x, int paragraph) {
  const int n = docFragment(x);
  if (n <= 0) return {};
  int m = paragraph;
  if (m <= 0) {
    const size_t frag = x.find(']');
    m = (x.substr(frag + 1, 6) == "/body/") ? parsePIndex(x, frag + 7) : 0;
    if (m <= 0) m = 1;
  }
  return "/body/DocFragment[" + std::to_string(n) + "]/body/p[" + std::to_string(m) + "]";
}

int shortFormParagraph(std::string_view x) {
  const int n = docFragment(x);
  if (n <= 0) return 0;
  const size_t frag = x.find(']');
  if (x.substr(frag + 1, 6) != "/body/") return 0;
  const int m = parsePIndex(x, frag + 7);
  if (m <= 0) return 0;
  const std::string exact = "/body/DocFragment[" + std::to_string(n) + "]/body/p[" + std::to_string(m) + "]";
  return x == exact ? m : 0;
}

int landingPage(std::optional<int> paraPage, std::optional<int> nextParaPage, int hint, int pageCount) {
  if (pageCount <= 0) return 0;
  const auto clampPage = [&](int p) { return p < 0 ? 0 : (p >= pageCount ? pageCount - 1 : p); };
  if (paraPage.has_value()) {
    const int first = clampPage(*paraPage);
    const int last = nextParaPage.has_value() ? clampPage(*nextParaPage) : pageCount - 1;
    return (hint >= first && hint <= last) ? hint : first;
  }
  return (hint >= 0 && hint < pageCount) ? hint : 0;
}

std::optional<Spot> parseSpotLine(std::string_view line) {
  if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
  if (line.empty() || line.size() > kMaxLine) return std::nullopt;
  JsonDocument doc;
  if (deserializeJson(doc, line.data(), line.size()) != DeserializationError::Ok) return std::nullopt;
  if (!doc.is<JsonObject>() || doc["v"].as<int>() != kVersion || !doc["id"].is<const char*>() ||
      !doc["pct"].is<double>() || !doc["by"].is<const char*>() || !doc["n"].is<uint64_t>()) {
    return std::nullopt;
  }
  Spot s;
  s.id = doc["id"].as<const char*>();
  // Quantize to the 1/10000 the writer uses, so a float JSON backend and a
  // re-read file compare equal and an unchanged spot never looks "further".
  s.pct = std::round(doc["pct"].as<double>() * 10000.0) / 10000.0;
  s.upd = doc["upd"] | 0u;
  s.by = doc["by"].as<const char*>();
  s.n = doc["n"].as<uint64_t>();
  for (JsonObjectConst l : doc["loc"].as<JsonArrayConst>()) {
    const char* k = l["k"] | "";
    const char* x = l["x"] | "";
    if (k[0] == '\0') continue;
    bool dup = std::string_view(k) == "xpointer" ? !s.progress.empty()
               : std::string_view(k) == "page"   ? s.pageCount > 0
                                                 : false;
    for (const auto& o : s.otherLoc) dup = dup || o.k == k;
    if (dup) continue;  // at most one per kind: first wins
    if (std::string_view(k) == "xpointer") {
      s.progress = x;
      const int frag = docFragment(s.progress);
      s.spine = frag > 0 ? frag - 1 : 0;
      continue;
    }
    if (std::string_view(k) == "page") {
      int page = 0;
      int count = 0;
      if (sscanf(x, "%d/%d", &page, &count) == 2 && page >= 1 && count >= page) {
        s.page = page - 1;
        s.pageCount = count;
        continue;
      }
    }
    s.otherLoc.push_back({k, x});
  }
  if (!validSpot(s)) return std::nullopt;
  return s;
}

bool formatSpotLine(const Spot& spot, std::string& out) {
  if (!validSpot(spot)) return false;
  JsonDocument doc;
  doc["v"] = kVersion;
  doc["id"] = spot.id;
  // Four decimals is 1/10000 of a book: finer than a page, and stable across round trips.
  doc["pct"] = std::round(spot.pct * 10000.0) / 10000.0;
  doc["upd"] = spot.upd;
  doc["by"] = spot.by;
  doc["n"] = spot.n;
  JsonArray loc = doc["loc"].to<JsonArray>();
  if (!spot.progress.empty() && spot.pageCount == 0) {  // TXT/XTC write only "page"
    const std::string x = spot.progress.size() <= kMaxLocX ? spot.progress : trimXPointer(spot.progress);
    if (!x.empty()) {
      JsonObject l = loc.add<JsonObject>();
      l["k"] = "xpointer";
      l["x"] = x;
    }
  }
  if (spot.pageCount > 0) {
    JsonObject l = loc.add<JsonObject>();
    l["k"] = "page";
    l["x"] = std::to_string(spot.page + 1) + "/" + std::to_string(spot.pageCount);
  }
  for (const auto& o : spot.otherLoc) {
    if (o.k == "xpointer" || o.k == "page") continue;
    JsonObject l = loc.add<JsonObject>();
    l["k"] = o.k;
    l["x"] = o.x;
  }
  std::string line;
  serializeJson(doc, line);
  if (line.size() > kMaxLine) return false;
  out = std::move(line);
  return true;
}

Merge mergeSpot(const Spot* local, const Spot& remote) {
  if (local == nullptr) return Merge::TakeRemote;
  return remote.pct > local->pct ? Merge::TakeRemote : Merge::KeepLocal;
}

Spot* SpotTable::findMutable(std::string_view id) {
  for (auto& s : spots_) {
    if (s.id == id) return &s;
  }
  return nullptr;
}

const Spot* SpotTable::find(std::string_view id) const {
  for (const auto& s : spots_) {
    if (s.id == id) return &s;
  }
  return nullptr;
}

size_t SpotTable::loadText(std::string_view text) {
  while (!text.empty()) {
    const size_t nl = text.find('\n');
    const std::string_view line = text.substr(0, nl);
    text = nl == std::string_view::npos ? std::string_view() : text.substr(nl + 1);
    if (line.empty() || line == "\r") continue;
    auto spot = parseSpotLine(line);
    if (!spot) {
      ++badLines_;
      continue;
    }
    applyRemote(*spot);
  }
  return spots_.size();
}

void SpotTable::setLocal(const Spot& spot) {
  if (Spot* s = findMutable(spot.id)) {
    Spot next = spot;
    keepOtherLoc(next, *s);
    *s = std::move(next);
  } else {
    spots_.push_back(spot);
  }
}

Merge SpotTable::applyRemote(const Spot& spot) {
  Spot* s = findMutable(spot.id);
  const Merge m = mergeSpot(s, spot);
  if (m == Merge::TakeRemote) {
    if (s) {
      Spot next = spot;
      keepOtherLoc(next, *s);
      *s = std::move(next);
    } else {
      spots_.push_back(spot);
    }
  }
  return m;
}

const Spot* SpotTable::latestBy(std::string_view device) const {
  const Spot* best = nullptr;
  for (const auto& s : spots_) {
    if (s.by == device && (best == nullptr || s.n > best->n)) best = &s;
  }
  return best;
}

std::string SpotTable::toText() const {
  std::string out;
  std::string line;
  for (const auto& s : spots_) {
    if (formatSpotLine(s, line)) {
      out += line;
      out += '\n';
    }
  }
  return out;
}

uint64_t SpotTable::maxN() const {
  uint64_t n = 0;
  for (const auto& s : spots_) n = s.n > n ? s.n : n;
  return n;
}

bool loadSpots(GoalVault::Fs& fs, SpotTable& table) {
  GoalVault::recover(fs, kSpotsPath);
  std::string text;
  if (fs.exists(kSpotsPath) && !fs.read(kSpotsPath, text, kMaxSpotsFile)) return false;
  table.loadText(text);
  return true;
}

Merge applyRemoteSpot(GoalVault::Fs& fs, const Spot& spot) {
  if (!validSpot(spot)) return Merge::KeepLocal;
  SpotTable table;
  if (!loadSpots(fs, table)) return Merge::KeepLocal;
  if (table.applyRemote(spot) != Merge::TakeRemote) return Merge::KeepLocal;
  return GoalVault::saveAtomic(fs, kSpotsPath, table.toText()) ? Merge::TakeRemote : Merge::KeepLocal;
}

bool saveOwnSpot(GoalVault::Fs& fs, Spot spot) {
  if (!validSpot(spot) || spot.by.empty()) return false;
  GoalVault::recover(fs, kSpotsPath);
  std::string text;
  if (fs.exists(kSpotsPath) && !fs.read(kSpotsPath, text, kMaxSpotsFile)) return false;
  SpotTable table;
  table.loadText(text);
  if (const Spot* old = table.find(spot.id)) {
    // Same place as last time: no write (a book reopened and closed again).
    Spot same = spot;
    same.n = old->n;
    same.upd = old->upd;
    keepOtherLoc(same, *old);
    std::string a;
    std::string b;
    if (formatSpotLine(same, a) && formatSpotLine(*old, b) && a == b) return true;
  }
  spot.n = table.maxN() + 1;
  table.setLocal(spot);
  return GoalVault::saveAtomic(fs, kSpotsPath, table.toText());
}

}  // namespace SyncVault
