#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

struct esp_efuse_desc_t {
  uint32_t block;
  uint32_t bit_start;
  uint32_t bit_count;
};

extern const esp_efuse_desc_t* ESP_EFUSE_USER_DATA[];

esp_err_t esp_efuse_read_field_blob(const esp_efuse_desc_t* field[], void* dst, size_t dst_size_bits);
