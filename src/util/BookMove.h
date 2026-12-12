#pragma once

#include "BookMovePlan.h"

// Moving a book is several steps: rename the book, rename its cache folder
// (whose name is a hash of the book path), then retarget recents, highlights,
// bookmarks, the reading log and the open-book path. A power cut between the
// first two used to leave the book with no cache, so it reopened at page 1 and
// the old cache sat orphaned.
//
// move() writes a small journal (/.crosspoint/book_move.txt) before the first
// rename and removes it after the last step. recoverOnBoot() finds a leftover
// journal and finishes the move (or undoes a half-done cache rename when the
// book itself never moved), so a cut at any point keeps the saved position.
namespace BookMove {

// Returns true when the book itself was moved. A failed cache rename is
// logged and not fatal, as before.
bool move(const BookMovePlan::Journal& journal);

// Call once on boot after the stores (recents, reading log, app state) load.
// Costs one exists() check when there is nothing to recover.
void recoverOnBoot();

}  // namespace BookMove
