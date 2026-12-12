#pragma once

#include <cstdint>

// One-time migration for firmware that defaults to the Aurelius HUD: a
// settings.json saved under an older theme is switched to Aurelius once.
// After the flag is stored, a later manual change in Settings is left alone.
inline constexpr uint8_t kAureliusUiTheme = 6;

// Returns true if uiTheme changed or the flag still needs to be written.
inline bool migrateToAureliusTheme(uint8_t& uiTheme, const bool alreadyMigrated) {
  if (alreadyMigrated) return false;
  uiTheme = kAureliusUiTheme;
  return true;
}
