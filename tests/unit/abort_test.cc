/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2020 ministar authors (synthetic project)
 */

#include "test_framework.hh"

#include <ministar/core/abort_source.hh>
#include <ministar/core/sleep.hh>

using namespace ministar;
using namespace std::chrono_literals;

MINISTAR_TEST_CASE(test_abort_source_callbacks) {
    abort_source as;
    int called = 0;
    auto sub1 = as.subscribe([&called] { ++called; });
    {
        auto sub2 = as.subscribe([&called] { called += 10; });
    }
    as.request_abort();
    MINISTAR_CHECK_EQUAL(called, 1);
    MINISTAR_CHECK(!as.subscribe([] {}));
    return make_ready_future<>();
}

MINISTAR_TEST_CASE(test_sleep_abortable_completes) {
    auto as = std::make_shared<abort_source>();
    return sleep_abortable(5ms, *as).finally([as] {});
}

MINISTAR_TEST_CASE(test_sleep_abortable_aborted) {
    auto as = std::make_shared<abort_source>();
    auto start = steady_clock_type::now();
    auto f = sleep_abortable(10s, *as);
    (void)sleep(5ms).then([as] {
        as->request_abort();
    });
    return f.then_wrapped([as, start] (future<> f) {
        MINISTAR_CHECK(f.failed());
        try {
            f.get();
        } catch (const sleep_aborted&) {
        }
        MINISTAR_CHECK(steady_clock_type::now() - start < 5s);
    });
}

MINISTAR_TEST_CASE(test_sleep_abortable_already_aborted) {
    auto as = std::make_shared<abort_source>();
    as->request_abort();
    return sleep_abortable(1s, *as).then_wrapped([as] (future<> f) {
        MINISTAR_CHECK(f.failed());
        f.ignore_ready_future();
    });
}

MINISTAR_TEST_MAIN()
