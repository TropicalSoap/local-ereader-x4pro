#pragma once

// Highlights, notes and bookmarks half of the shared sync vault
// (docs/SYNC_PLAN.md): /.crosspoint/sync/highlights.jsonl, notes.jsonl and
// bookmarks.jsonl, line for line what the companion Android app writes
// (core/vault MarkVaultLine, LocalVaultCodec.encodeMarkLine,
// LocalVaultMerger.mergeMarks). Same shape in all three files; the file name
// is the kind. Pure C++ with ArduinoJson so the host tests cover it.
//
// {"v":1,"id","book","pct","ch","y","label","quote","note","deleted","upd","by","n"}
//   id    16 hex: md5("<kind>|<book>|<payload>") cut to 16 (kind hl / nt / bm)
//   book  32-char lowercase KOReader partial MD5
//   pct   0..1 through the book, y 0..1 through the chapter, both 4 decimals
//   ch    chapter (spine) index
//   deleted  tombstone: same id, label/quote/note emptied, higher n wins
// Lines stay at most 512 bytes: over that, label/quote/note are cut on UTF-8
// character boundaries with the app's budget steps.

#include <GoalVault.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace MarkVault {

enum class Kind : uint8_t { Highlight, Note, Bookmark };

constexpr char kHighlightsPath[] = "/.crosspoint/sync/highlights.jsonl";
constexpr char kNotesPath[] = "/.crosspoint/sync/notes.jsonl";
constexpr char kBookmarksPath[] = "/.crosspoint/sync/bookmarks.jsonl";
const char* pathFor(Kind kind);

struct MarkLine {
  std::string id;
  std::string book;
  double pct = 0;
  int32_t ch = 0;
  double y = 0;
  std::string label;
  std::string quote;
  std::string note;
  bool deleted = false;
  uint64_t upd = 0;
  std::string by;
  uint64_t n = 0;
};

// --- the app's helpers, byte for byte -----------------------------------------
std::string md5Hex(std::string_view data);
// Kotlin String.trim(): Unicode whitespace at both ends.
std::string trimWs(std::string_view s);
// Lowercase; the 32 hex digits when that is what is left, else the lowercased text.
std::string normalizeDocId(std::string_view docId);
// Clamped to 0..1 and rounded half up to 4 decimals.
double roundPct4(double value);
// Kotlin Double.toString of a roundPct4 value ("0.0", "1.0E-4", "0.25", "1.0").
std::string kotlinPct4(double rounded);
// Longest prefix of whole UTF-8 characters within maxBytes.
std::string trimUtf8(std::string_view text, size_t maxBytes);
// UTF-16 length, as Kotlin's String.length counts (merge tie-breaker).
size_t utf16Length(std::string_view s);

std::string bookmarkId(std::string_view book, int32_t chapterIndex, double y);
std::string highlightId(std::string_view book, std::string_view quote);
std::string noteId(std::string_view book, std::string_view note, std::string_view quote = {});

// --- lines and files ----------------------------------------------------------
// nullopt for torn or malformed lines, lines over 512 bytes, or a missing id/book.
std::optional<MarkLine> parseLine(std::string_view line);
// One line, no newline, always within 512 bytes (empty only for an empty id).
std::string formatLine(const MarkLine& mark);
std::vector<MarkLine> parse(std::string_view text, size_t* bad = nullptr);
std::string text(const std::vector<MarkLine>& marks);

// Same rules as the app: higher n, then newer upd, then the tombstone, then the
// longer quote / note / label, then the larger by. Blank fields are filled from
// the losing line unless the winner is a tombstone. Sorted by book, then id.
MarkLine mergeLine(const MarkLine& local, const MarkLine& remote);
std::vector<MarkLine> merge(const std::vector<MarkLine>& local, const std::vector<MarkLine>& remote);

// --- the reader's own marks ---------------------------------------------------
// From the reader's per-book files. chapterPage/chapterPages give y.
MarkLine fromHighlight(const std::string& book, std::string_view quote, double pct, int32_t spine, uint32_t chapterPage,
                       uint32_t chapterPages);
MarkLine fromBookmark(const std::string& book, std::string_view name, std::string_view summary, double pct,
                      int32_t spine, uint32_t chapterPage, uint32_t chapterPages);

enum class Mode : uint8_t {
  // A save of the book's whole list: new and edited marks are written, and this
  // device's marks of the book that are gone become tombstones.
  Save,
  // First look at a book's legacy files: only ids the vault has never seen are
  // added. Nothing is edited, revived or deleted.
  Migrate,
};

// Applies one book's current marks (all from this device, by) to the vault
// lines. n for each change is one past the highest n in the file. True if
// anything changed.
bool applyOwn(std::vector<MarkLine>& vault, const std::string& book, const std::vector<MarkLine>& current,
              const std::string& by, uint64_t upd, Mode mode);

// recover -> read -> applyOwn -> saveAtomic (only on change). A file over
// GoalVault::kMaxFile or unreadable is left alone (false), never overwritten.
bool saveOwn(GoalVault::Fs& fs, Kind kind, const std::string& book, const std::vector<MarkLine>& current,
             const std::string& by, uint64_t upd, Mode mode);

}  // namespace MarkVault
