#pragma once

// Host build is not an IDF target. CONFIG_IDF_TARGET_ESP32 stays undefined so
// the C3/S3 efuse serial field is compiled and then fails closed.
