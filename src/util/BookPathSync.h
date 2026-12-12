#pragma once

#include <string>

// Retarget per-book satellite files when a book moves. Pass the old and new cache folders when the
// caller renamed them, so Recents' cover path follows; leave them empty to keep the cover as it is.
void remapBookPath(const std::string& oldPath, const std::string& newPath, const std::string& oldCachePath = "",
                   const std::string& newCachePath = "");
