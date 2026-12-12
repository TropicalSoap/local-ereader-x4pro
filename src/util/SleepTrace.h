#pragma once

// Diagnostic sleep/wake diary. Serial + append-only SD file.
// Does not change GPIO or power behavior.

void sleepTraceLine(const char* line);

// Print the last ~2 KB of the diary at info so a USB session can confirm
// overnight wakes without File Transfer. Call only after Storage is ready
// and we are staying awake.
void sleepTraceDumpRecent();
