/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include "test_framework.hh"

#include <ministar/core/reactor.hh>
#include <ministar/core/smp.hh>

#include <atomic>

using namespace ministar;

MINISTAR_TEST_CASE(test_submit_to_other_shard) {
    if (smp::count < 2) {
        return make_ready_future<>();
    }
    return smp::submit_to(1, [] {
        return this_shard_id();
    }).then([] (unsigned id) {
        MINISTAR_CHECK_EQUAL(id, 1u);
    });
}

MINISTAR_TEST_CASE(test_submit_to_returns_future) {
    return smp::submit_to(smp::count - 1, [] {
        return make_ready_future<int>(7);
    }).then([] (int v) {
        MINISTAR_CHECK_EQUAL(v, 7);
    });
}

MINISTAR_TEST_CASE(test_submit_to_exception) {
    return smp::submit_to(smp::count - 1, [] {
        throw std::runtime_error("remote failure");
    }).then_wrapped([] (future<> f) {
        MINISTAR_CHECK(f.failed());
        f.ignore_ready_future();
    });
}

MINISTAR_TEST_CASE(test_invoke_on_all) {
    static std::atomic<unsigned> calls;
    calls = 0;
    return smp::invoke_on_all([] {
        calls.fetch_add(1);
    }).then([] {
        MINISTAR_CHECK_EQUAL(calls.load(), smp::count);
    });
}

MINISTAR_TEST_CASE(test_submit_to_order) {
    // Calls submitted from one shard to another run in submission order.
    auto order = std::make_shared<std::vector<int>>();
    std::vector<future<>> futures;
    for (int i = 0; i < 10; ++i) {
        futures.push_back(smp::submit_to(smp::count - 1, [i] {
            return i;
        }).then([order] (int i) {
            order->push_back(i);
        }));
    }
    return when_all_succeed(std::move(futures)).then([order] {
        MINISTAR_CHECK_EQUAL(order->size(), 10u);
        for (int i = 0; i < 10; ++i) {
            MINISTAR_CHECK_EQUAL((*order)[i], i);
        }
    });
}

MINISTAR_TEST_MAIN()
