/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2020 ministar authors (synthetic project)
 */

#include "test_framework.hh"

#include <ministar/core/coroutine.hh>
#include <ministar/core/sleep.hh>
#include <ministar/coroutine/lambda.hh>

#if __cpp_impl_coroutine

using namespace ministar;
using namespace std::chrono_literals;

static future<int> add_later(int a, int b) {
    co_await sleep(1ms);
    co_return a + b;
}

static future<> fail_later() {
    co_await sleep(1ms);
    throw std::runtime_error("failed in coroutine");
}

static future<int> fail_without_throw() {
    co_await coroutine::return_exception(std::runtime_error("no throw"));
    co_return 0;
}

MINISTAR_TEST_CASE(test_coroutine_value) {
    int r = co_await add_later(2, 3);
    MINISTAR_CHECK_EQUAL(r, 5);
}

MINISTAR_TEST_CASE(test_coroutine_ready_future) {
    int r = co_await make_ready_future<int>(9);
    MINISTAR_CHECK_EQUAL(r, 9);
}

MINISTAR_TEST_CASE(test_coroutine_exception) {
    bool caught = false;
    try {
        co_await fail_later();
    } catch (const std::runtime_error&) {
        caught = true;
    }
    MINISTAR_CHECK(caught);
}

MINISTAR_TEST_CASE(test_return_exception) {
    bool caught = false;
    try {
        co_await fail_without_throw();
    } catch (const std::runtime_error& e) {
        caught = std::string(e.what()) == "no throw";
    }
    MINISTAR_CHECK(caught);
}

MINISTAR_TEST_CASE(test_maybe_yield) {
    for (int i = 0; i < 1000; ++i) {
        co_await coroutine::maybe_yield();
    }
}

MINISTAR_TEST_CASE(test_lambda_coroutine_wrapper) {
    std::string captured = "kept";
    std::string seen;
    co_await make_ready_future<>().then(coroutine::lambda([&seen, captured] () -> future<> {
        co_await sleep(1ms);
        seen = captured;
    }));
    MINISTAR_CHECK_EQUAL(seen, "kept");
}

#endif

MINISTAR_TEST_MAIN()
