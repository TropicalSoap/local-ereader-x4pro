#include "GoalVaultSd.h"

#include <ArduinoJson.h>
#include <GoalVault.h>
#include <HalStorage.h>
#include <KOReaderDocumentId.h>
#include <Logging.h>
#include <esp_random.h>

#include <cstdio>
#include <map>
#include <string>

namespace GoalVaultSd {
namespace {

class SdFs final : public GoalVault::Fs {
 public:
  bool exists(const std::string& p) override { return Storage.exists(p.c_str()); }
  bool read(const std::string& p, std::string& out, size_t maxBytes) override {
    HalFile f;
    if (!Storage.openFileForRead("GVLT", p, f)) return false;
    const size_t size = f.fileSize();
    if (size > maxBytes) {
      f.close();
      return false;
    }
    out.assign(size, '\0');
    size_t got = 0;
    while (got < size) {
      const int n = f.read(&out[got], size - got);
      if (n <= 0) break;
      got += static_cast<size_t>(n);
    }
    f.close();
    return got == size;
  }
  bool write(const std::string& p, std::string_view d) override {
    // A fresh card has no /.crosspoint/sync yet: make it (and its parents) first.
    const std::string dir = GoalVault::parentDir(p);
    if (!dir.empty() && !Storage.ensureDirectoryExists(dir.c_str())) return false;
    HalFile f;
    if (!Storage.openFileForWrite("GVLT", p, f)) return false;
    const size_t n = f.write(d.data(), d.size());
    const bool ok = n == d.size() && f.sync();
    f.close();
    return ok;
  }
  bool rename(const std::string& a, const std::string& b) override { return Storage.rename(a.c_str(), b.c_str()); }
  bool remove(const std::string& p) override { return Storage.remove(p.c_str()); }
};

// This reader's vault id ("rdr-" + 8 random hex digits: no serials or MACs),
// from meta.json, created on first use. Empty if meta.json exists but can't be
// read: then nothing is written, so another tool's meta.json is never clobbered.
std::string deviceIdOn(SdFs& fs) {
  static std::string cached;
  if (!cached.empty()) return cached;
  GoalVault::recover(fs, GoalVault::kMetaPath);
  std::string text;
  if (fs.exists(GoalVault::kMetaPath)) {
    JsonDocument doc;
    if (!fs.read(GoalVault::kMetaPath, text, 8192) || deserializeJson(doc, text) != DeserializationError::Ok) {
      return {};
    }
    const char* dev = doc["device"] | "";
    const size_t len = std::char_traits<char>::length(dev);
    if (len == 0 || len > 32) return {};
    cached = dev;
    return cached;
  }
  char id[16];
  std::snprintf(id, sizeof(id), "rdr-%08x", static_cast<unsigned>(esp_random()));
  JsonDocument doc;
  doc["v"] = GoalVault::kVersion;
  doc["device"] = id;
  doc["n"] = 0;
  doc["seen"].to<JsonObject>();
  serializeJson(doc, text);
  if (!GoalVault::saveAtomic(fs, GoalVault::kMetaPath, text)) return {};
  cached = id;
  return cached;
}

}  // namespace

std::string deviceId() {
  SdFs fs;
  return deviceIdOn(fs);
}

std::string docIdFor(const std::string& bookPath) {
  static std::map<std::string, std::string> ids;  // book path -> doc id, this boot
  auto it = ids.find(bookPath);
  if (it == ids.end()) {
    if (ids.size() >= 16) ids.clear();
    it = ids.emplace(bookPath, KOReaderDocumentId::calculate(bookPath)).first;
  }
  return it->second;
}

GoalVault::Fs& fs() {
  static SdFs sd;
  return sd;
}

void mirrorDays(const std::vector<std::pair<uint32_t, uint32_t>>& ymdPages) {
  if (!Storage.ensureDirectoryExists(GoalVault::kDir)) return;
  SdFs fs;
  const std::string by = deviceIdOn(fs);
  if (by.empty()) {
    LOG_ERR("GVLT", "no device id; days.jsonl not written");
    return;
  }
  if (!GoalVault::saveOwnDays(fs, GoalVault::daysFromLog(ymdPages, by, 0))) {
    LOG_ERR("GVLT", "days.jsonl save failed");
  }
}

bool saveChunks(const std::vector<PendingChunk>& chunks) {
  if (!Storage.ensureDirectoryExists(GoalVault::kDir)) return false;
  SdFs fs;
  const std::string by = deviceIdOn(fs);
  if (by.empty()) return false;
  std::vector<GoalVault::ChunkLine> lines;
  for (const auto& c : chunks) {
    const std::string id = docIdFor(c.bookPath);
    const auto day = GoalVault::epochDayFromYmd(c.ymd);
    if (!day || !GoalVault::isDocId(id)) continue;  // unreadable book: its chunk is dropped
    auto line = GoalVault::makeChunk(id, *day, c.startPercent, c.pages, c.pagesLeftAtStart, c.remDays, c.done, c.keep);
    line.by = by;
    lines.push_back(std::move(line));
  }
  if (lines.empty()) return true;
  if (!GoalVault::saveChunks(fs, lines)) {
    LOG_ERR("GVLT", "chunks.jsonl save failed");
    return false;
  }
  return true;
}

}  // namespace GoalVaultSd
