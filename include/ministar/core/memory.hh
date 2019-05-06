/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <cstddef>
#include <cstdint>

namespace ministar::memory {

// A small per-shard pool allocator for buffers. Objects up to max_small_size
// come from per-shard free lists; bigger ones go to malloc. Memory freed on
// a shard that does not own it is handed back to the owner.

constexpr size_t min_small_size = 16;
constexpr size_t max_small_size = 4096;
constexpr unsigned nr_size_classes = 9;  // 16, 32, ..., 4096
constexpr size_t span_size = 64 * 1024;

struct statistics {
    uint64_t mallocs = 0;
    uint64_t frees = 0;
    uint64_t cross_shard_frees = 0;
    uint64_t large_allocations = 0;
    uint64_t spans = 0;
};

void init_local_pool();
void* allocate(size_t size);
void free(void* ptr) noexcept;
size_t object_size(const void* ptr) noexcept;
statistics stats() noexcept;
void reset_local_stats() noexcept;

// Index of the size class that holds size bytes, or nr_size_classes if it is
// too big for the pools.
constexpr unsigned size_class_of(size_t size) noexcept {
    unsigned idx = 0;
    size_t cls = min_small_size;
    while (cls < size && idx < nr_size_classes) {
        cls <<= 1;
        ++idx;
    }
    return idx;
}

constexpr size_t class_size(unsigned idx) noexcept {
    return min_small_size << idx;
}

static_assert(size_class_of(1) == 0);
static_assert(size_class_of(16) == 0);
static_assert(size_class_of(17) == 1);
static_assert(size_class_of(4096) == 8);
static_assert(size_class_of(4097) == nr_size_classes);

}
