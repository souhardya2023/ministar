/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include <ministar/core/memory.hh>
#include <ministar/core/reactor.hh>

#include <array>
#include <cassert>
#include <cstdlib>
#include <mutex>
#include <new>
#include <vector>

namespace ministar::memory {

namespace {

constexpr unsigned max_shards = 256;
constexpr uint32_t large_class = 0xffff;

struct alignas(16) chunk_header {
    uint32_t owner;
    uint32_t size_class;
};

static_assert(sizeof(chunk_header) == 16);

struct free_object {
    free_object* next;
};

struct cpu_pool {
    std::array<free_object*, nr_size_classes> free_lists{};
    std::vector<void*> spans;
    statistics stats;
    // Objects freed by other shards, protected by foreign_lock.
    std::mutex foreign_lock;
    free_object* foreign_frees = nullptr;
    unsigned id = 0;

    ~cpu_pool() {
        for (auto* s : spans) {
            std::free(s);
        }
    }

    void refill(unsigned idx) {
        size_t obj = class_size(idx) + sizeof(chunk_header);
        auto* span = static_cast<char*>(std::malloc(span_size));
        if (!span) {
            throw std::bad_alloc();
        }
        spans.push_back(span);
        ++stats.spans;
        for (size_t off = 0; off + obj <= span_size; off += obj) {
            auto* h = reinterpret_cast<chunk_header*>(span + off);
            h->owner = id;
            h->size_class = idx;
            auto* fo = reinterpret_cast<free_object*>(h + 1);
            fo->next = free_lists[idx];
            free_lists[idx] = fo;
        }
    }

    void drain_foreign() noexcept {
        free_object* list;
        {
            std::lock_guard<std::mutex> g(foreign_lock);
            list = std::exchange(foreign_frees, nullptr);
        }
        while (list) {
            auto* next = list->next;
            push_local(list);
            list = next;
        }
    }

    void push_local(free_object* fo) noexcept {
        auto* h = reinterpret_cast<chunk_header*>(fo) - 1;
        fo->next = free_lists[h->size_class];
        free_lists[h->size_class] = fo;
    }

    void* allocate(size_t size) {
        ++stats.mallocs;
        unsigned idx = size_class_of(size);
        if (idx == nr_size_classes) {
            ++stats.large_allocations;
            auto* h = static_cast<chunk_header*>(std::malloc(size + sizeof(chunk_header)));
            if (!h) {
                throw std::bad_alloc();
            }
            h->owner = id;
            h->size_class = large_class;
            return h + 1;
        }
        if (!free_lists[idx]) {
            drain_foreign();
            if (!free_lists[idx]) {
                refill(idx);
            }
        }
        auto* fo = free_lists[idx];
        free_lists[idx] = fo->next;
        return fo;
    }
};

std::array<cpu_pool*, max_shards> all_pools{};
thread_local cpu_pool* local_pool = nullptr;

cpu_pool& get_local_pool() {
    if (!local_pool) {
        init_local_pool();
    }
    return *local_pool;
}

}

void init_local_pool() {
    if (local_pool) {
        return;
    }
    auto id = this_shard_id();
    assert(id < max_shards);
    // Pools live until the process exits: other shards may still hand back
    // objects after this shard stopped.
    local_pool = new cpu_pool();
    local_pool->id = id;
    all_pools[id] = local_pool;
}

void* allocate(size_t size) {
    return get_local_pool().allocate(size);
}

void free(void* ptr) noexcept {
    if (!ptr) {
        return;
    }
    auto* h = static_cast<chunk_header*>(ptr) - 1;
    if (h->size_class == large_class) {
        if (local_pool) {
            ++local_pool->stats.frees;
        }
        std::free(h);
        return;
    }
    auto& pool = get_local_pool();
    ++pool.stats.frees;
    if (h->owner == pool.id) {
        pool.push_local(static_cast<free_object*>(ptr));
        return;
    }
    ++pool.stats.cross_shard_frees;
    auto* owner = all_pools[h->owner];
    auto* fo = static_cast<free_object*>(ptr);
    std::lock_guard<std::mutex> g(owner->foreign_lock);
    fo->next = owner->foreign_frees;
    owner->foreign_frees = fo;
}

size_t object_size(const void* ptr) noexcept {
    auto* h = static_cast<const chunk_header*>(ptr) - 1;
    return h->size_class == large_class ? 0 : class_size(h->size_class);
}

statistics stats() noexcept {
    return local_pool ? local_pool->stats : statistics{};
}

void reset_local_stats() noexcept {
    if (local_pool) {
        local_pool->stats = {};
    }
}

}
