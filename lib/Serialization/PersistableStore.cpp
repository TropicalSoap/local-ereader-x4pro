#include "PersistableStore.h"

#include <HalStorage.h>
#include <Logging.h>
#include <ObfuscationUtils.h>

#include <cstdio>
#include <cstring>
#include <limits>

#ifdef AURELIUS_HOST_SIM
#include <unistd.h>

#include <cstdlib>
#endif

namespace {
#ifdef AURELIUS_HOST_SIM
// Host-sim only, compiled out of every device build. AURELIUS_SIM_CUT=
// persist:<path substring>:<step> ends the process at that step of the first
// save that would change the file, the way pulling the battery would, so
// scripts/sim/powercut.py can check what the card holds and what the next boot
// does with it. Steps: tmp-partial, tmp-written, bak-removed, rotated, published.
void simCut(const char* path, const String& json, const char* step) {
  const char* spec = std::getenv("AURELIUS_SIM_CUT");
  if (!spec || strncmp(spec, "persist:", 8) != 0) return;
  const char* want = spec + 8;
  const char* colon = strrchr(want, ':');
  if (!colon || strcmp(colon + 1, step) != 0) return;
  if (!strstr(path, std::string(want, static_cast<size_t>(colon - want)).c_str())) return;
  if (Storage.exists(path) && Storage.readFile(path) == json) return;  // not a change
  if (strcmp(step, "tmp-partial") == 0) {
    std::string tmp = std::string(path) + ".tmp";
    Storage.writeFile(tmp.c_str(), json.substring(0, json.length() / 2));
  }
  _exit(0);
}
#define SIM_CUT(step) simCut(path, json, step)
#else
#define SIM_CUT(step) ((void)0)
#endif

bool makeSiblingPath(char* out, size_t outSize, const char* path, const char* suffix) {
  if (!out || !path || !suffix || outSize < 8) return false;
  const int n = snprintf(out, outSize, "%s%s", path, suffix);
  return n > 0 && static_cast<size_t>(n) < outSize;
}
}  // namespace

bool PersistableStoreBase::writeDocToFile(const char* path, const JsonDocument& doc, const bool preserveBackup) {
  Storage.mkdir("/.crosspoint");
  const size_t expectedLen = measureJson(doc);
  String json;
  json.reserve(expectedLen);
  const size_t written = serializeJson(doc, json);
  if (written != expectedLen || json.length() != expectedLen) {
    LOG_ERR("PERSIST", "Truncated JSON serialization for %s (%u/%u bytes)", path, static_cast<unsigned>(json.length()),
            static_cast<unsigned>(expectedLen));
    return false;
  }

  char tmp[384];
  char bak[384];
  if (!makeSiblingPath(tmp, sizeof(tmp), path, ".tmp") || !makeSiblingPath(bak, sizeof(bak), path, ".bak")) {
    LOG_ERR("PERSIST", "Path too long for atomic write: %s", path);
    return false;
  }

  // Write the new document next to the live file. SDCardManager::writeFile
  // deletes-then-creates, so using a .tmp sibling means a crash cannot leave
  // the live settings/progress file truncated.
  SIM_CUT("tmp-partial");
  Storage.remove(tmp);
  if (!Storage.writeFile(tmp, json)) {
    LOG_ERR("PERSIST", "Failed to write %s", tmp);
    Storage.remove(tmp);
    return false;
  }

  SIM_CUT("tmp-written");
  if (Storage.exists(path)) {
    if (preserveBackup && Storage.exists(bak)) {
      // Repairing a corrupt/empty live file after recovering from .bak: never
      // rotate the broken primary over the only valid backup.
      if (!Storage.remove(path)) {
        LOG_ERR("PERSIST", "Could not remove corrupt %s before repair", path);
        Storage.remove(tmp);
        return false;
      }
    } else {
      Storage.remove(bak);
      SIM_CUT("bak-removed");
      if (!Storage.rename(path, bak)) {
        // The live file is still the last good copy. Deleting it here, after
        // path.bak was already removed, leaves nothing to load on the next boot.
        LOG_ERR("PERSIST", "Could not rotate %s to backup; keeping it", path);
        Storage.remove(tmp);
        return false;
      }
    }
  }

  SIM_CUT("rotated");
  if (!Storage.rename(tmp, path)) {
    LOG_ERR("PERSIST", "Failed to publish %s", path);
    if (!preserveBackup && Storage.exists(bak) && !Storage.exists(path)) {
      Storage.rename(bak, path);
    }
    Storage.remove(tmp);
    return false;
  }
  SIM_CUT("published");
  return true;
}

bool PersistableStoreBase::readDocFromFile(const char* path, JsonDocument& doc) {
  if (!Storage.exists(path)) {
    return false;  // Expected on first boot — not an error.
  }
  String json = Storage.readFile(path);
  if (json.isEmpty()) {
    LOG_ERR("PERSIST", "Failed to read %s (empty)", path);
    return false;
  }
  auto error = deserializeJson(doc, json);
  if (error) {
    LOG_ERR("PERSIST", "JSON parse error in %s: %s", path, error.c_str());
    return false;
  }
  return true;
}

bool PersistableStoreBase::readDocFromFileWithBackup(const char* path, JsonDocument& doc, bool& usedBackup) {
  usedBackup = false;
  if (readDocFromFile(path, doc)) return true;

  char bak[384];
  if (!makeSiblingPath(bak, sizeof(bak), path, ".bak")) return false;
  if (!readDocFromFile(bak, doc)) return false;

  usedBackup = true;
  LOG_ERR("PERSIST", "Using backup %s after unreadable %s", bak, path);
  return true;
}

std::string PersistableStoreBase::extractPassword(JsonVariantConst doc, bool& needsResave) {
  bool valid = false;
  return extractPassword(doc, needsResave, std::numeric_limits<size_t>::max(), valid);
}

std::string PersistableStoreBase::extractPassword(JsonVariantConst doc, bool& needsResave, const size_t maxLength,
                                                  bool& valid) {
  valid = true;
  bool ok = false;
  bool tooLong = false;
  std::string pass = obfuscation::deobfuscateFromBase64(doc["password_obf"] | "", maxLength, &ok, &tooLong);
  if (tooLong) {
    valid = false;
    return "";
  }
  if (!ok) {
    // Deobfuscation failed — fall back to legacy plaintext password.
    const char* legacyPassword = doc["password"] | "";
    const size_t legacyLength = strlen(legacyPassword);
    if (legacyLength > maxLength) {
      valid = false;
      return "";
    }
    pass.assign(legacyPassword, legacyLength);
    if (!pass.empty()) needsResave = true;
  }
  // A successfully decoded empty string is a legitimate value; preserve as-is.
  return pass;
}
