#pragma once

// Per-book reading status for the Library filters (All / Reading / Unread /
// Finished), kept in RAM so a filter switch never touches the SD card.
//
// /.crosspoint/library_status.bin: "BKST", version 1, a u16 count, then one
// 6-byte entry per book {u32 path hash (FNV-1a), u8 percent 0..100, u8 flags},
// sorted by hash, then a CRC-32 over everything before it. Updated only when a
// book closes, finishes, moves or is deleted; never per page turn. Saved with
// GoalVault's temp -> backup -> rename.

#include <GoalVault.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace BookStatus {

constexpr char kPath[] = "/.crosspoint/library_status.bin";
constexpr size_t kMaxBooks = 4096;  // 24 KB on the card, 32 KB in RAM at most
constexpr uint8_t kVersion = 1;
constexpr int kFinishedPercent = 99;

enum class Status : uint8_t { Unread, Reading, Finished };

// Unread: never opened, or 0% and not finished. Reading: 1..98%. Finished:
// 99% or more, or marked finished.
Status classify(bool opened, int percent, bool finished);

uint32_t pathHash(std::string_view path);

// Library shelves, in tab order. All keeps every book; the other three are a
// partition: each book lands in exactly one of them.
enum class Filter : uint8_t { All, Reading, Unread, Finished };
constexpr int kFilterCount = 4;
bool matches(Filter filter, Status status);

// The Library sort, one hold steps it: NEWEST, OLDEST, TITLE A-Z, TITLE Z-A,
// AUTHOR A-Z, AUTHOR Z-A, then around. kind: 0 recent, 1 title, 2 author.
struct Sort {
  uint8_t kind = 0;
  bool descending = true;
};
Sort nextSort(Sort sort);
const char* sortLabel(Sort sort);  // "SORT NEWEST" ... HUD caps, ASCII only

class Store;

// Positions (into pathsInOrder) whose book passes the filter, order kept:
// filtering never re-sorts, it only hides.
std::vector<uint16_t> filterOrder(const std::vector<std::string>& pathsInOrder, const Store& store, Filter filter);

struct Entry {
  uint32_t hash = 0;
  uint8_t percent = 0;
  uint8_t flags = 0;  // bit 0: finished
  bool finished() const { return (flags & 1u) != 0; }
};

class Store {
 public:
  // Replaces the table from file bytes. False (table emptied) if the bytes
  // are not a whole, valid file: wrong magic or version, bad length or CRC.
  bool parse(std::string_view bytes);
  std::string serialize() const;

  Status statusOf(std::string_view path) const;
  const Entry* find(std::string_view path) const;

  // A book closed at percent; finished sticks once set. True if anything changed.
  bool noteClose(std::string_view path, int percent, bool finished = false);
  bool noteMove(std::string_view from, std::string_view to);
  bool noteRemove(std::string_view path);

  size_t size() const { return entries_.size(); }
  void clear() { entries_.clear(); }

 private:
  Entry* findMutable(uint32_t hash);
  std::vector<Entry> entries_;  // sorted by hash
};

// Recover, read and parse; a missing, corrupt or oversized file leaves an
// empty table (the next save writes a clean one). True if a file was loaded.
bool load(GoalVault::Fs& fs, Store& store);
bool save(GoalVault::Fs& fs, const Store& store);

}  // namespace BookStatus
