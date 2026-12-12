#pragma once

namespace freeink {
// The simulator already reports UC8179. Do not rewrite the profile.
inline bool applyXteinkDisplayController() { return true; }
}  // namespace freeink
