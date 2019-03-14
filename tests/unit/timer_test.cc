/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include "test_framework.hh"

#include <ministar/core/loop.hh>
#include <ministar/core/reactor.hh>
#include <ministar/core/sleep.hh>
#include <ministar/core/timer.hh>

using namespace ministar;
using namespace std::chrono_literals;

MINISTAR_TEST_CASE(test_sleep) {
    auto start = steady_clock_type::now();
    return sleep(20ms).then([start] {
        MINISTAR_CHECK(steady_clock_type::now() - start >= 20ms);
    });
}

MINISTAR_TEST_CASE(test_timer_cancel) {
    auto fired = std::make_shared<bool>(false);
    auto t = std::make_shared<timer>([fired] { *fired = true; });
    t->arm(10ms);
    MINISTAR_CHECK(t->cancel());
    return sleep(30ms).then([fired, t] {
        MINISTAR_CHECK(!*fired);
    });
}

MINISTAR_TEST_CASE(test_periodic_timer) {
    auto count = std::make_shared<int>(0);
    auto t = std::make_shared<timer>();
    t->set_callback([count] { ++*count; });
    t->arm_periodic(5ms);
    return sleep(60ms).then([count, t] {
        t->cancel();
        MINISTAR_CHECK(*count >= 3);
    });
}

MINISTAR_TEST_CASE(test_repeat_many_ready_iterations) {
    // Enough iterations to go through the "yield to the reactor" path.
    auto n = std::make_shared<int>(0);
    return repeat([n] {
        return ++*n == 10000 ? stop_iteration::yes : stop_iteration::no;
    }).then([n] {
        MINISTAR_CHECK_EQUAL(*n, 10000);
    });
}

MINISTAR_TEST_CASE(test_do_until_with_sleep) {
    auto n = std::make_shared<int>(0);
    return do_until([n] { return *n == 3; }, [n] {
        return sleep(1ms).then([n] { ++*n; });
    }).then([n] {
        MINISTAR_CHECK_EQUAL(*n, 3);
    });
}

MINISTAR_TEST_CASE(test_do_for_each) {
    auto v = std::make_shared<std::vector<int>>(std::vector<int>{1, 2, 3, 4});
    auto sum = std::make_shared<int>(0);
    return do_for_each(*v, [sum] (int x) {
        *sum += x;
    }).then([sum, v] {
        MINISTAR_CHECK_EQUAL(*sum, 10);
    });
}

MINISTAR_TEST_MAIN()
