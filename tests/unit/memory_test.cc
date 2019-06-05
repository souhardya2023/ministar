/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include "test_framework.hh"

#include <ministar/core/memory.hh>
#include <ministar/core/smp.hh>
#include <ministar/core/temporary_buffer.hh>

#include <cstring>

using namespace ministar;

MINISTAR_TEST_CASE(test_size_classes) {
    for (size_t size : {1, 16, 17, 100, 1000, 4096}) {
        void* p = memory::allocate(size);
        MINISTAR_CHECK(memory::object_size(p) >= size);
        std::memset(p, 0xaa, size);
        memory::free(p);
    }
    return make_ready_future<>();
}

MINISTAR_TEST_CASE(test_large_allocation) {
    auto before = memory::stats().large_allocations;
    void* p = memory::allocate(100000);
    std::memset(p, 1, 100000);
    memory::free(p);
    MINISTAR_CHECK_EQUAL(memory::stats().large_allocations, before + 1);
    return make_ready_future<>();
}

MINISTAR_TEST_CASE(test_reuse_after_free) {
    void* a = memory::allocate(64);
    memory::free(a);
    void* b = memory::allocate(64);
    MINISTAR_CHECK(a == b);
    memory::free(b);
    return make_ready_future<>();
}

MINISTAR_TEST_CASE(test_cross_shard_free) {
    if (smp::count < 2) {
        return make_ready_future<>();
    }
    void* p = memory::allocate(128);
    auto addr = reinterpret_cast<uintptr_t>(p);
    return smp::submit_to(1, [addr] {
        auto before = memory::stats().cross_shard_frees;
        memory::free(reinterpret_cast<void*>(addr));
        return memory::stats().cross_shard_frees - before;
    }).then([] (uint64_t n) {
        MINISTAR_CHECK_EQUAL(n, 1u);
    });
}

MINISTAR_TEST_CASE(test_temporary_buffer_share) {
    auto buf = temporary_buffer<char>::copy_of("hello world");
    auto w = buf.share(6, 5);
    buf.trim(5);
    MINISTAR_CHECK_EQUAL(buf.view(), "hello");
    MINISTAR_CHECK_EQUAL(w.view(), "world");
    return make_ready_future<>();
}

MINISTAR_TEST_MAIN()
