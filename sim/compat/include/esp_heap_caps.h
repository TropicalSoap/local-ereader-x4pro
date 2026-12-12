#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#ifndef MALLOC_CAP_DEFAULT
#define MALLOC_CAP_DEFAULT (1 << 0)
#endif
#ifndef MALLOC_CAP_INTERNAL
#define MALLOC_CAP_INTERNAL (1 << 1)
#endif
#ifndef MALLOC_CAP_SPIRAM
#define MALLOC_CAP_SPIRAM (1 << 2)
#endif
#ifndef MALLOC_CAP_8BIT
#define MALLOC_CAP_8BIT (1 << 3)
#endif
#ifndef MALLOC_CAP_DMA
#define MALLOC_CAP_DMA (1 << 4)
#endif

inline void* heap_caps_malloc(size_t size, uint32_t) { return malloc(size); }
inline void heap_caps_free(void* ptr) { free(ptr); }
inline size_t heap_caps_get_free_size(uint32_t) { return 256 * 1024 * 1024; }
inline size_t heap_caps_get_total_size(uint32_t) { return 256 * 1024 * 1024; }
inline size_t heap_caps_get_minimum_free_size(uint32_t) { return 256 * 1024 * 1024; }
inline size_t heap_caps_get_largest_free_block(uint32_t) { return 64 * 1024 * 1024; }
