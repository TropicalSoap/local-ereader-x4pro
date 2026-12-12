#pragma once

// The official simulator does not ship esp_sleep.h. Aurelius logs the wake
// cause at boot. The host has no sleep controller; the cause stays undefined.
inline int esp_sleep_get_wakeup_cause() { return 0; }
