#pragma once

// Reader side of the shared sync vault (docs/SYNC_PLAN.md, "Local data format").
// Pure C++ with ArduinoJson only, so the host unit tests cover it. File access
// goes through the small Fs interface; the device adapter lives in src/sync.
//
// Limits pinned in the plan: whole-file JSON <= 8 KB, JSONL lines <= 512 B,
// BLE records <= 2 KB. Every file and record carries "v":1.

#include <GoalVault.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace SyncVault {

// Shared with the rest of the vault (lib/GoalVault): one "v", one line cap,
// one directory, one atomic save and one boot recovery for every file.
constexpr int kVersion = GoalVault::kVersion;
constexpr size_t kMaxLine = GoalVault::kMaxLine;
constexpr size_t kMaxRecord = 2048;
constexpr size_t kMaxWholeFile = 8192;
// spots.jsonl holds one line per book (~200 B): 64 KB is ~300 books, read whole.
constexpr size_t kMaxSpotsFile = GoalVault::kMaxFile;

constexpr char kSpotsPath[] = "/.crosspoint/sync/spots.jsonl";

// One reading spot. `pct` is 0..1 and decides the furthest spot; `n` is the
// writing device's counter and orders that device's own edits; `upd` is UTC
// seconds and only a hint (the reader clock can be unset, then 0).
// One device-native exact spot in a spots line's "loc" list (SYNC_PLAN,
// Dec 6): {"k":kind,"x":value}, at most one per kind, x <= kMaxLocX bytes.
struct Loc {
  std::string k;
  std::string x;
};
constexpr size_t kMaxLocX = 96;

// spots.jsonl line: {"v":1,"id","pct","upd","by","n","loc"}. pct alone
// decides furthest-wins; loc is informational.
struct Spot {
  std::string id;        // KOReader partial MD5, 32 lowercase hex
  std::string progress;  // loc "xpointer", e.g. /body/DocFragment[4]/body/p[2]; empty if none
  double pct = 0;
  int32_t spine = 0;      // EPUB: from the xpointer's DocFragment[N] (N-1). RAM / wire only
  int32_t page = 0;       // 0-based page: within the chapter (EPUB, RAM / wire only) or book (TXT/XTC)
  int32_t pageCount = 0;  // TXT/XTC: total pages; > 0 writes loc "page" as "<page+1>/<count>"
  uint32_t upd = 0;
  std::string by;  // device id
  uint64_t n = 0;
  std::vector<Loc> otherLoc;  // kinds this reader doesn't use (cfi, unknown): kept unchanged
};

// Shortens an xpointer to /body/DocFragment[N]/body/p[M]. M counts every <p>
// in the chapter body in document order (1-based, any depth); it should be the
// paragraph at the top of the page. Pass it as `paragraph` when known (the
// reader works it out from the book). Without it, M is taken from the path
// only when the path's first step is a body-level p[M], else 1 (chapter start).
// Empty if there is no DocFragment[N].
std::string trimXPointer(std::string_view x, int paragraph = 0);

// M from an exact short form /body/DocFragment[N]/body/p[M]; 0 for anything else.
int shortFormParagraph(std::string_view x);

// Page to open in the chapter a synced EPUB spot names (same layout -> same page).
// paraPage / nextParaPage: pages holding the start of p[M] and p[M+1]; no
// nextParaPage means p[M] is the chapter's last paragraph (runs to the end).
// hint: pageInSection. p[M] decides; the hint only picks among the pages p[M]
// spans. No p[M]: the hint if it is in range, else the chapter start.
int landingPage(std::optional<int> paraPage, std::optional<int> nextParaPage, int hint, int pageCount);

inline bool isDocId(std::string_view s) { return GoalVault::isDocId(s); }

// One spots.jsonl line (no trailing newline). nullopt for anything malformed,
// over kMaxLine, wrong version, bad id or pct outside 0..1.
std::optional<Spot> parseSpotLine(std::string_view line);
// False (out untouched) if the spot is invalid or would exceed kMaxLine.
bool formatSpotLine(const Spot& spot, std::string& out);

enum class Merge : uint8_t {
  TakeRemote,  // no local spot, or the remote one is further
  KeepLocal,   // local is further or equal: never move backward
};
// Compares by percentage only. Equal percentages keep the local spot.
Merge mergeSpot(const Spot* local, const Spot& remote);

class SpotTable {
 public:
  // Parses JSONL text; bad or overlong lines are skipped and counted. Duplicate
  // ids keep the furthest spot. Returns the number of spots kept.
  size_t loadText(std::string_view text);
  const Spot* find(std::string_view id) const;
  // This device's own reading: replaces the book's line in either direction
  // (the reader moved there itself).
  void setLocal(const Spot& spot);
  // A spot from another device: applied only if further (never backward).
  Merge applyRemote(const Spot& spot);
  // The spot with the highest `n` written by `device`, if any.
  const Spot* latestBy(std::string_view device) const;
  // Highest n in the table (0 when empty).
  uint64_t maxN() const;
  std::string toText() const;
  size_t size() const { return spots_.size(); }
  size_t badLines() const { return badLines_; }

 private:
  Spot* findMutable(std::string_view id);
  std::vector<Spot> spots_;
  size_t badLines_ = 0;
};

// This reader's own spot for one book (book close): replaces the book's line
// in either direction, keeping loc kinds this reader doesn't use. n is one past
// the highest n in the file, so the reader needs no counter of its own.
// recover -> read -> merge -> GoalVault::saveAtomic, and only when the line
// changed. An unreadable or oversized file is left alone (false).
bool saveOwnSpot(GoalVault::Fs& fs, Spot spot);

// recover -> read spots.jsonl into table. False (table untouched) when the file
// is unreadable or too big; a missing file is an empty table.
bool loadSpots(GoalVault::Fs& fs, SpotTable& table);
// A spot from another device (Bluetooth pull): saved only when further.
Merge applyRemoteSpot(GoalVault::Fs& fs, const Spot& spot);

}  // namespace SyncVault
