#include "HighlightFile.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>
#include <PersistableStore.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#ifdef AURELIUS_HOST_SIM
#include <unistd.h>
#endif

#include "HighlightUtil.h"
#include "MarkVaultSd.h"
#include "TaskWatchdog.h"

namespace {
#ifdef AURELIUS_HOST_SIM
// Host-sim only, compiled out of every device build. AURELIUS_SIM_CUT=
// highlights-vault:<step> ends the process at that step of the vault write,
// the way pulling the battery would. Steps: tmp-partial, tmp-written,
// bak-removed, rotated, published.
void simVaultCut(const char* tmpPath, const char* step) {
  const char* spec = std::getenv("AURELIUS_SIM_CUT");
  if (!spec) return;
  static constexpr char kPrefix[] = "highlights-vault:";
  if (strncmp(spec, kPrefix, sizeof(kPrefix) - 1) != 0) return;
  if (strcmp(spec + sizeof(kPrefix) - 1, step) != 0) return;
  if (strcmp(step, "tmp-partial") == 0) {
    const String full = Storage.readFile(tmpPath);
    Storage.writeFile(tmpPath, full.substring(0, full.length() / 2));
  }
  _exit(0);
}
#define VAULT_CUT(step) simVaultCut(tmp.c_str(), step)
#else
#define VAULT_CUT(step) ((void)0)
#endif

bool writeJson(const char* path, const std::vector<HighlightEntry>& highlights, bool preserveBackup = false);

bool loadFromPath(const char* path, std::vector<HighlightEntry>& highlights) {
  JsonDocument doc;
  bool usedBackup = false;
  if (!PersistableStoreBase::readDocFromFileWithBackup(path, doc, usedBackup)) return false;

  JsonArray arr = doc["highlights"].as<JsonArray>();
  if (arr.isNull()) return false;
  const size_t n = std::min(static_cast<size_t>(arr.size()), HighlightFile::MAX_HIGHLIGHTS);
  highlights.reserve(n);
  for (JsonObject obj : arr) {
    if (highlights.size() >= HighlightFile::MAX_HIGHLIGHTS) break;
    highlights.emplace_back();
    auto& h = highlights.back();
    h.xpath = obj["xpath"] | "";
    h.percentage = obj["percentage"] | static_cast<float>(0);
    h.quote = obj["quote"] | "";
    h.computedSpineIndex = obj["si"] | static_cast<uint16_t>(0);
    h.computedChapterPageCount = obj["pc"] | static_cast<uint16_t>(0);
    h.computedChapterProgress = obj["pp"] | static_cast<uint16_t>(0);
    if (!obj["vo"].isNull()) {
      h.visibleTextOffset = obj["vo"] | static_cast<uint32_t>(0);
      h.hasVisibleTextOffset = true;
    }
  }
  if (usedBackup) writeJson(path, highlights, /*preserveBackup=*/true);
  return true;
}

bool writeJson(const char* path, const std::vector<HighlightEntry>& highlights, const bool preserveBackup) {
  JsonDocument doc;
  JsonArray arr = doc["highlights"].to<JsonArray>();
  const size_t n = std::min(highlights.size(), HighlightFile::MAX_HIGHLIGHTS);
  for (size_t i = 0; i < n; i++) {
    const auto& h = highlights[i];
    JsonObject obj = arr.add<JsonObject>();
    obj["xpath"] = h.xpath;
    obj["percentage"] = h.percentage;
    obj["quote"] = h.quote;
    obj["si"] = h.computedSpineIndex;
    obj["pc"] = h.computedChapterPageCount;
    obj["pp"] = h.computedChapterProgress;
    if (h.hasVisibleTextOffset) obj["vo"] = h.visibleTextOffset;
  }
  return PersistableStoreBase::writeDocToFile(path, doc, preserveBackup);
}

bool writeChunk(HalFile& f, const char* data, const size_t len) {
  return len == 0 || f.write(reinterpret_cast<const uint8_t*>(data), len) == len;
}

bool writeText(HalFile& f, const char* s) { return writeChunk(f, s, std::strlen(s)); }

void writeVault() {
  const std::string dir = HighlightUtil::getHighlightsDir();
  const auto files = Storage.listFiles(dir.c_str(), 256);
  const std::string vault = HighlightUtil::getVaultPath();
  const char* path = vault.c_str();
  const std::string tmp = vault + ".tmp";
  const std::string bak = vault + ".bak";

  // A previous cut may have left only the backup. Put the live name back
  // first so a new save never starts from a missing vault.
  if (!Storage.exists(path) && Storage.exists(bak.c_str())) {
    Storage.rename(bak.c_str(), path);
  }

  // Stream the vault directly to a temp file rather than building one huge
  // Arduino String in DRAM (which can OOM/truncate on ESP32-C3).
  Storage.remove(tmp.c_str());
  bool ok = false;
  {
    HalFile f;
    if (!Storage.openFileForWrite("HL", tmp, f)) {
      LOG_ERR("HL", "Failed to open highlights vault temp %s", tmp.c_str());
      return;
    }
    ok = writeText(f, "# Highlights\n\n");
    bool any = false;
    for (const auto& name : files) {
      resetTaskWatchdogIfSubscribed();
      if (!ok) break;
      const char* n = name.c_str();
      const size_t len = name.length();
      if (len < 5 || std::strcmp(n + len - 5, ".json") != 0) continue;
      if (std::strcmp(n, "all.json") == 0) continue;
      std::string filePath = dir;
      filePath += n;
      std::vector<HighlightEntry> highlights;
      if (!loadFromPath(filePath.c_str(), highlights) || highlights.empty()) continue;
      any = true;
      ok = writeText(f, "## ") && writeChunk(f, n, len) && writeText(f, "\n\n");
      for (const auto& h : highlights) {
        if (!ok) break;
        ok = writeText(f, "> ") && writeChunk(f, h.quote.data(), h.quote.size()) && writeText(f, "\n\n");
      }
    }
    if (ok && !any) {
      ok = writeText(f, "_No highlights._\n");
    }
    if (ok) ok = f.sync();
    if (!f.close()) ok = false;
  }

  if (!ok) {
    LOG_ERR("HL", "Failed to write highlights vault %s", tmp.c_str());
    Storage.remove(tmp.c_str());
    return;
  }

  VAULT_CUT("tmp-partial");
  VAULT_CUT("tmp-written");
  if (Storage.exists(path)) {
    Storage.remove(bak.c_str());
    VAULT_CUT("bak-removed");
    if (!Storage.rename(path, bak.c_str())) {
      // The live file is still the last good copy. Do not delete it.
      LOG_ERR("HL", "Could not rotate %s to backup; keeping it", path);
      Storage.remove(tmp.c_str());
      return;
    }
  }

  VAULT_CUT("rotated");
  if (!Storage.rename(tmp.c_str(), path)) {
    LOG_ERR("HL", "Failed to publish %s", path);
    if (Storage.exists(bak.c_str()) && !Storage.exists(path)) {
      Storage.rename(bak.c_str(), path);
    }
    Storage.remove(tmp.c_str());
    return;
  }
  VAULT_CUT("published");
}
}  // namespace

bool HighlightFile::load(const std::string& bookPath, std::vector<HighlightEntry>& highlights) {
  highlights.clear();
  const std::string canonical = HighlightUtil::getCanonicalPath(bookPath);
  if (loadFromPath(canonical.c_str(), highlights)) {
    LOG_DBG("HL", "Loaded %zu highlights from canonical store", highlights.size());
    return true;
  }
  const std::string legacy = HighlightUtil::getLegacyCanonicalPath(bookPath);
  if (legacy != canonical && loadFromPath(legacy.c_str(), highlights)) {
    LOG_INF("HL", "Imported %zu highlights from legacy name", highlights.size());
    Storage.mkdir(HighlightUtil::getHighlightsDir().c_str());
    if (writeJson(canonical.c_str(), highlights)) {
      Storage.remove(legacy.c_str());
      Storage.remove((legacy + ".bak").c_str());
    }
    return true;
  }
  const std::string sidecar = HighlightUtil::getSidecarJsonPath(bookPath);
  if (loadFromPath(sidecar.c_str(), highlights)) {
    LOG_INF("HL", "Imported %zu highlights from sidecar; copying to canonical store", highlights.size());
    Storage.mkdir(HighlightUtil::getHighlightsDir().c_str());
    writeJson(canonical.c_str(), highlights);
    return true;
  }
  return false;
}

bool HighlightFile::loadSidecar(const std::string& sidecarPath, std::vector<HighlightEntry>& highlights) {
  highlights.clear();
  return loadFromPath(sidecarPath.c_str(), highlights);
}

bool HighlightFile::save(const std::string& bookPath, const std::vector<HighlightEntry>& highlights,
                         const char* bookTitle, const bool updateVault) {
  (void)bookTitle;
  Storage.mkdir(HighlightUtil::getHighlightsDir().c_str());
  const std::string canonical = HighlightUtil::getCanonicalPath(bookPath);
  if (!writeJson(canonical.c_str(), highlights)) {
    LOG_ERR("HL", "Failed to save canonical highlights %s", canonical.c_str());
    return false;
  }
  // Shared sync vault (highlights.jsonl): adds, edits and deletes from this list.
  MarkVaultSd::mirrorHighlights(bookPath, highlights);
  if (updateVault) writeVault();
  return true;
}

void HighlightFile::rebuildVault() {
  Storage.mkdir(HighlightUtil::getHighlightsDir().c_str());
  writeVault();
}

void HighlightFile::recoverVault() {
  const std::string path = HighlightUtil::getVaultPath();
  const std::string bak = path + ".bak";
  if (Storage.exists(path.c_str())) {
    HalFile f;
    if (Storage.openFileForRead("HL", path, f) && f.size() > 0) return;
  }
  if (!Storage.exists(bak.c_str())) return;
  {
    HalFile f;
    if (!Storage.openFileForRead("HL", bak, f) || f.size() == 0) return;
  }
  if (Storage.exists(path.c_str())) Storage.remove(path.c_str());
  if (!Storage.rename(bak.c_str(), path.c_str())) {
    LOG_ERR("HL", "Failed to restore highlights vault %s from backup", path.c_str());
  }
}
