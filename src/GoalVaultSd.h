#pragma once

#include <GoalVault.h>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "ReadingLog.h"

// SD side of lib/GoalVault: mirrors the reader's own reading days into
// /.crosspoint/sync/days.jsonl (shared with the companion Android app).
namespace GoalVaultSd {

// (YYYYMMDD, pages) for every day reading_log.json holds. Called after a
// successful reading-log save; a failure only logs and is retried next save.
// The SD card behind the vault files (also used by BookStatusSd).
GoalVault::Fs& fs();

// This reader's vault id from meta.json ("rdr-" + 8 random hex), created on
// first use; empty when meta.json exists but can't be read.
std::string deviceId();
// KOReader partial MD5 of the book file, worked out once per book per boot.
std::string docIdFor(const std::string& bookPath);

void mirrorDays(const std::vector<std::pair<uint32_t, uint32_t>>& ymdPages);

// Writes chunk updates to chunks.jsonl. The book id (KOReader partial MD5) is
// worked out once per book per boot. False if nothing could be saved.
bool saveChunks(const std::vector<PendingChunk>& chunks);

}  // namespace GoalVaultSd
