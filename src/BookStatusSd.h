#pragma once

#include <BookStatus.h>

#include <string>

// Device side of lib/BookStatus: the table lives in RAM after the first use;
// the card is written only when a book closes, finishes, moves or is deleted.
namespace BookStatusSd {

BookStatus::Status statusOf(const std::string& path);
// Snapshot of the table for a filter pass (one lock, then RAM only).
BookStatus::Store snapshot();
void noteClose(const std::string& path, int percent, bool finished = false);
void noteMove(const std::string& from, const std::string& to);
void noteRemove(const std::string& path);

}  // namespace BookStatusSd
