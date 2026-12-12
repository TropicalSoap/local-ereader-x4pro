#pragma once

#include <cstdlib>
#include <vector>

// When a whole-book percent change in the recents list must reach the card
// right away. Every recent.json save rewrites the whole file with a
// .tmp/.bak rotation (one file write plus four directory operations), so the
// reader no longer does that on every page turn that nudges the percent:
//
//   - finishing (reaching 100) or un-finishing a book saves at once, because
//     the finished count and the shelf's done stamp read the saved value;
//   - otherwise a save happens once the percent has moved kRecentProgressStep
//     points from the saved value;
//   - the reader flushes the rest when it exits, which includes going to sleep.
//
// The list in RAM always holds the current percent, so the home screen shows
// it without a save. A power cut mid-session can leave the saved percent up
// to kRecentProgressStep - 1 points behind; the reading position itself is
// saved separately on every page turn (ProgressFile).
constexpr int kRecentProgressStep = 5;

inline bool recentProgressNeedsSaveNow(int savedPercent, int percent) {
  if (percent == savedPercent) return false;
  if (percent >= 100 || savedPercent >= 100) return true;
  return std::abs(percent - savedPercent) >= kRecentProgressStep;
}

// toJson() notes the percent it wrote into each book's serializedPercent (-1 = nothing), and the
// save calls this once the write's result is known. Only a write that reached the card moves
// savedPercent, so a failed write leaves flushProgress() and setProgress() something to retry; marking
// the percent as saved while serializing would have made a failed write look done.
template <typename Book>
void recentProgressAfterWrite(const std::vector<Book>& books, const bool written) {
  // The percent fields are mutable bookkeeping, so a const list (a const save) can advance them.
  for (const auto& book : books) {
    if (written && book.serializedPercent >= 0) book.savedPercent = book.serializedPercent;
    book.serializedPercent = -1;
  }
}
