#pragma once

#include <HalStorage.h>
#include <Logging.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace ProgressFile {

// Reader progress lives in two fixed-size slot files beside the book cache:
// `progress.a` and `progress.b`. Each save overwrites the OLDER slot in place
// with a 32-byte record (magic, version, length, sequence number, payload,
// CRC-32), so the newer slot is never touched while it is being replaced:
//
//   - A save cut short by a power loss or crash leaves a torn slot whose CRC
//     fails; read() then uses the other slot, the previous good save.
//   - A save that was written but corrupted on the card (wrong bytes, right
//     length) also fails the CRC and falls back the same way.
//   - A save is one open + one 32-byte write. It never creates, truncates,
//     removes or renames a file once both slots exist, so a page turn changes
//     no FAT chain or directory entry. The old tmp + remove + rename scheme cost
//     a create, a cluster allocation, a remove and a rename on every page turn.
//     Overwriting bytes inside an already-allocated cluster cannot leave a
//     broken cluster chain (the issue #2275 failure, which came from truncating
//     progress.bin in place).
//
// Cards written by older firmware hold `progress.bin` (and maybe a leftover
// `progress.bin.tmp`). read() still recovers those when neither slot is valid;
// the first save afterwards writes a slot, and the slots win from then on.
// progress.bin is left as it was, so an older firmware flashed later reopens
// the book at its last pre-upgrade position rather than at the start.

namespace detail {

constexpr size_t kSlotSize = 32;
constexpr size_t kMaxPayload = 16;
constexpr uint8_t kMagic0 = 'A';
constexpr uint8_t kMagic1 = 'P';
constexpr uint8_t kVersion = 1;
constexpr size_t kCrcOffset = 24;

inline uint32_t crc32(const uint8_t* data, size_t len) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

inline void put32(uint8_t* p, uint32_t v) {
  p[0] = v & 0xFF;
  p[1] = (v >> 8) & 0xFF;
  p[2] = (v >> 16) & 0xFF;
  p[3] = (v >> 24) & 0xFF;
}

inline uint32_t get32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

struct Slot {
  bool valid = false;
  uint32_t seq = 0;
  uint8_t len = 0;
  uint8_t payload[kMaxPayload] = {};
};

inline void encode(uint8_t out[kSlotSize], uint32_t seq, const uint8_t* data, size_t len) {
  std::memset(out, 0, kSlotSize);
  out[0] = kMagic0;
  out[1] = kMagic1;
  out[2] = kVersion;
  out[3] = static_cast<uint8_t>(len);
  put32(out + 4, seq);
  std::memcpy(out + 8, data, len);
  put32(out + kCrcOffset, crc32(out, kCrcOffset));
}

inline Slot decode(const uint8_t* in, size_t got) {
  Slot s;
  if (got < kSlotSize) return s;
  if (in[0] != kMagic0 || in[1] != kMagic1 || in[2] != kVersion) return s;
  if (in[3] == 0 || in[3] > kMaxPayload) return s;
  if (get32(in + kCrcOffset) != crc32(in, kCrcOffset)) return s;
  s.valid = true;
  s.len = in[3];
  s.seq = get32(in + 4);
  std::memcpy(s.payload, in + 8, s.len);
  return s;
}

// True when sequence a is newer than b (wrap-safe; a book needs 2^31 saves to wrap).
inline bool newer(uint32_t a, uint32_t b) { return static_cast<int32_t>(a - b) > 0; }

inline std::string slotPath(const std::string& cachePath, int slot) {
  return cachePath + (slot == 0 ? "/progress.a" : "/progress.b");
}

inline Slot readSlot(const std::string& path) {
  // Storage.open, not openFileForRead: a missing slot is normal and should not log.
  HalFile f = Storage.open(path.c_str(), O_RDONLY);
  if (!f) return {};
  uint8_t buf[kSlotSize];
  const int got = f.read(buf, kSlotSize);
  return decode(buf, got > 0 ? static_cast<size_t>(got) : 0);
}

// Newest valid slot: -1 when neither slot holds a valid record.
struct Newest {
  int slot = -1;
  uint32_t seq = 0;
};

inline Newest pickNewest(const Slot& a, const Slot& b) {
  if (a.valid && (!b.valid || !newer(b.seq, a.seq))) return {0, a.seq};
  if (b.valid) return {1, b.seq};
  return {};
}

// The newest slot of the book saved or read last, so a page-turn save costs
// one open instead of two reads plus a write. Rebuilt from the card on a miss.
struct Cache {
  std::string cachePath;
  Newest newest;
};

inline Cache& cache() {
  static Cache c;
  return c;
}

inline void remember(const std::string& cachePath, Newest n) {
  cache().cachePath = cachePath;
  cache().newest = n;
}

}  // namespace detail

// Drops the remembered newest slot (tests; or after files changed behind our back).
inline void forgetCache() { detail::remember({}, {}); }

// Saves `len` bytes (at most 16) of reader progress into the older slot.
// Returns true only if the whole 32-byte record was written.
inline bool writeAtomic(const std::string& cachePath, const uint8_t* data, size_t len) {
  using namespace detail;
  if (len == 0 || len > kMaxPayload) {
    LOG_ERR("PRG", "Progress record of %u bytes does not fit a slot", (unsigned)len);
    return false;
  }
  Newest newest;
  if (cache().cachePath == cachePath) {
    newest = cache().newest;
  } else {
    newest = pickNewest(readSlot(slotPath(cachePath, 0)), readSlot(slotPath(cachePath, 1)));
  }
  const int target = newest.slot == 0 ? 1 : 0;
  const uint32_t seq = newest.slot < 0 ? 1 : newest.seq + 1;

  uint8_t rec[kSlotSize];
  encode(rec, seq, data, len);
  const std::string path = slotPath(cachePath, target);
  size_t written = 0;
  bool synced = false;
  {
    // No O_TRUNC: overwrite the record in place so the file keeps its cluster.
    HalFile f = Storage.open(path.c_str(), O_RDWR | O_CREAT);
    if (!f) {
      LOG_ERR("PRG", "Could not open progress slot for write: %s", path.c_str());
      forgetCache();
      return false;
    }
    f.seekSet(0);
    written = f.write(rec, kSlotSize);
    // write() only fills SdFat's buffer; sync() is what puts the bytes on the
    // card. A save is only done when both worked.
    synced = written == kSlotSize && f.sync();
  }
  if (written != kSlotSize) {
    LOG_ERR("PRG", "Short write saving progress to %s: %u/%u bytes", path.c_str(), (unsigned)written,
            (unsigned)kSlotSize);
    // The other slot still holds the previous good save; rescan before the next try.
    forgetCache();
    return false;
  }
  if (!synced) {
    LOG_ERR("PRG", "Could not flush progress to %s", path.c_str());
    // Same as a short write: never remember this slot as the newest, or the
    // next save would overwrite the other slot, the only good copy.
    forgetCache();
    return false;
  }
  remember(cachePath, {target, seq});
  return true;
}

// Reads saved progress into `data` (up to `maxLen` bytes) and returns the
// number of bytes read, or -1 when there is none.
//
// The newest slot with a valid CRC wins. With no valid slot, a legacy
// progress.bin from older firmware is read; when that is missing or empty but a
// complete progress.bin.tmp is there (a legacy save that stopped between
// "remove old" and "rename new"), the temp is used and, when `promote` is set,
// renamed into place. Callers only accept whole record lengths.
inline int read(const char* module, const std::string& cachePath, uint8_t* data, size_t maxLen, bool promote = true) {
  using namespace detail;
  {
    const Slot a = readSlot(slotPath(cachePath, 0));
    const Slot b = readSlot(slotPath(cachePath, 1));
    const Newest n = pickNewest(a, b);
    if (n.slot >= 0) {
      remember(cachePath, n);
      const Slot& s = n.slot == 0 ? a : b;
      const size_t got = s.len < maxLen ? s.len : maxLen;
      std::memcpy(data, s.payload, got);
      return static_cast<int>(got);
    }
    remember(cachePath, {});
  }

  const std::string finalPath = cachePath + "/progress.bin";
  {
    HalFile f;
    if (Storage.openFileForRead(module, finalPath, f)) {
      const int got = f.read(data, maxLen);
      // An empty progress.bin (left by older firmware's in-place writes) falls
      // through to the temp, if any; otherwise it reads as none.
      if (got > 0) return got;
    }
  }
  const std::string tmpPath = cachePath + "/progress.bin.tmp";
  int got = -1;
  {
    HalFile f;
    if (!Storage.openFileForRead(module, tmpPath, f)) return -1;
    got = f.read(data, maxLen);
  }
  if (got <= 0) return -1;
  LOG_INF("PRG", "Recovered progress from an interrupted save: %s (%d bytes)", tmpPath.c_str(), got);
  if (promote) {
    // Only an empty or missing progress.bin gets here; rename will not overwrite it.
    Storage.remove(finalPath.c_str());
    if (!Storage.rename(tmpPath.c_str(), finalPath.c_str())) {
      LOG_ERR("PRG", "Could not promote recovered progress: %s", finalPath.c_str());
    }
  }
  return got;
}

}  // namespace ProgressFile
