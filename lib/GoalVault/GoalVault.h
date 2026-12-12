#pragma once

// Goal half of the shared sync vault (docs/SYNC_PLAN.md, "Local data format"):
// days.jsonl and chunks.jsonl, line for line what the companion Android app writes
// (core/vault DayVaultLine / ChunkVaultLine). Pure C++ with ArduinoJson, so the
// host tests cover it; file access goes through the small Fs interface.
//
// Every line carries "v":1 and is at most 512 bytes. "day" is days since
// 1970-01-01. Each device writes only its own days lines; the daily total is
// the sum, and the streak is computed from the lines, never stored.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace GoalVault {

constexpr int kVersion = 1;
constexpr size_t kMaxLine = 512;
constexpr size_t kMaxFile = 64 * 1024;
constexpr size_t kMaxChunks = 120;  // the app keeps the newest 120 chunk lines
// Shared goal math: 1000 visible characters make one goal page on both devices.
constexpr uint32_t kCharsPerPage = 1000;

constexpr char kDir[] = "/.crosspoint/sync";
constexpr char kDaysPath[] = "/.crosspoint/sync/days.jsonl";
constexpr char kChunksPath[] = "/.crosspoint/sync/chunks.jsonl";
constexpr char kMetaPath[] = "/.crosspoint/sync/meta.json";

// Goal pages for a character count, rounded up.
inline uint32_t pagesForChars(uint64_t chars) {
  return static_cast<uint32_t>((chars + kCharsPerPage - 1) / kCharsPerPage);
}

// YYYYMMDD -> days since 1970-01-01; nullopt for an impossible date.
std::optional<int64_t> epochDayFromYmd(uint32_t ymd);

struct DayLine {
  int64_t day = 0;
  std::string by;
  int32_t pages = 0;
  bool done = false;
  uint64_t upd = 0;
  uint64_t n = 0;
};

struct ChunkLine {
  std::string id;  // KOReader partial MD5, 32 lowercase hex
  int64_t day = 0;
  double startPct = 0;
  double targetPct = 0;
  int32_t pages = 0;
  int32_t chars = 0;
  int32_t remDays = 0;
  bool done = false;
  bool keep = false;
  uint64_t upd = 0;
  std::string by;
  uint64_t n = 0;
};

bool isDocId(std::string_view s);

// One line, no newline. nullopt for anything malformed, over kMaxLine or not "v":1.
std::optional<DayLine> parseDayLine(std::string_view line);
std::optional<ChunkLine> parseChunkLine(std::string_view line);
// False (out untouched) if the record is invalid or the line would pass kMaxLine.
bool formatDayLine(const DayLine& d, std::string& out);
bool formatChunkLine(const ChunkLine& c, std::string& out);

// JSONL text -> records; bad lines are skipped and counted in *bad.
std::vector<DayLine> parseDays(std::string_view text, size_t* bad = nullptr);
std::vector<ChunkLine> parseChunks(std::string_view text, size_t* bad = nullptr);
// Records -> JSONL text (one line each, trailing newline); unformattable records are dropped.
std::string daysText(const std::vector<DayLine>& days);
std::string chunksText(const std::vector<ChunkLine>& chunks);

// Same rules as the app: one line per (day, by); higher n wins, then newer upd;
// pages take the max and done is sticky. Sorted by day, then by.
std::vector<DayLine> mergeDays(const std::vector<DayLine>& local, const std::vector<DayLine>& remote);
// One line per (id, day): earliest start, sticky done/keep, plan from the newer
// edit. Sorted by day, then id; the newest kMaxChunks are kept.
std::vector<ChunkLine> mergeChunks(const std::vector<ChunkLine>& local, const std::vector<ChunkLine>& remote);

// The reader's own days from reading_log.json (YYYYMMDD -> pages) as vault
// lines: a day with pages counts as a reading day (done), so the streak the
// reader shows today carries over.
std::vector<DayLine> daysFromLog(const std::vector<std::pair<uint32_t, uint32_t>>& ymdPages, const std::string& by,
                                 uint64_t n);

// Current streak: consecutive done days ending today or yesterday (sum over devices).
int streak(const std::vector<DayLine>& days, int64_t today);

// Today's chunk (docs/SYNC_PLAN.md, start% -> target%): from startPct, read
// pages of the pagesLeftAtStart goal pages the book had left at day start.
double chunkTargetPct(double startPct, uint32_t pages, uint32_t pagesLeftAtStart);
// A chunks.jsonl line for that plan; by is filled in by the writer.
ChunkLine makeChunk(const std::string& id, int64_t day, double startPct, uint32_t pages, uint32_t pagesLeftAtStart,
                    int32_t remDays, bool done, bool keep);
// True once per chunk: today's pages are done (need > 0, nothing remaining)
// and the Keep reading / Stop for today prompt hasn't shown today.
inline bool chunkPromptDue(uint32_t need, uint32_t remaining, uint32_t promptedYmd, uint32_t todayYmd) {
  return need > 0 && remaining == 0 && todayYmd != 0 && promptedYmd != todayYmd;
}

class Fs {
 public:
  virtual ~Fs() = default;
  virtual bool exists(const std::string& path) = 0;
  // False if missing, unreadable or larger than maxBytes (never truncates).
  virtual bool read(const std::string& path, std::string& out, size_t maxBytes) = 0;
  virtual bool write(const std::string& path, std::string_view data) = 0;
  virtual bool rename(const std::string& from, const std::string& to) = 0;
  virtual bool remove(const std::string& path) = 0;
};

// path.tmp is written and read back, the live file moves to path.bak,
// path.tmp becomes the live file, path.bak goes. A failure keeps the old file.
bool saveAtomic(Fs& fs, const std::string& path, std::string_view data);
// Folder holding path ("/.crosspoint/sync" for kMetaPath); "" for a file at the root.
std::string parentDir(const std::string& path);
// Before reading: a missing live file with a .bak restores the .bak; a
// leftover .tmp is never trusted and is removed.
void recover(Fs& fs, const std::string& path);

// Merges this device's days into days.jsonl, keeping other devices' lines.
bool saveOwnDays(Fs& fs, const std::vector<DayLine>& own);
// Merges chunk lines into chunks.jsonl (newest kMaxChunks kept). Writes only on change.
bool saveChunks(Fs& fs, const std::vector<ChunkLine>& lines);

}  // namespace GoalVault
