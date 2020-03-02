/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include "test_framework.hh"

#include <ministar/core/future.hh>
#include <ministar/core/do_with.hh>

#include <stdexcept>

using namespace ministar;

MINISTAR_TEST_CASE(test_ready_future_then) {
    return make_ready_future<int>(3).then([] (int x) {
        return x * 2;
    }).then([] (int x) {
        MINISTAR_CHECK_EQUAL(x, 6);
    });
}

MINISTAR_TEST_CASE(test_promise_resolves_later) {
    auto pr = std::make_shared<promise<int>>();
    auto f = pr->get_future().then([] (int x) {
        MINISTAR_CHECK_EQUAL(x, 42);
    });
    MINISTAR_CHECK(!f.available());
    pr->set_value(42);
    return f;
}

MINISTAR_TEST_CASE(test_exception_skips_then) {
    return make_exception_future<int>(std::runtime_error("boom")).then([] (int) {
        MINISTAR_CHECK(false);
    }).then_wrapped([] (future<> f) {
        MINISTAR_CHECK(f.failed());
        f.ignore_ready_future();
    });
}

MINISTAR_TEST_CASE(test_throw_in_continuation) {
    return make_ready_future<>().then([] {
        throw std::runtime_error("from continuation");
    }).handle_exception([] (std::exception_ptr ex) {
        MINISTAR_CHECK(bool(ex));
    });
}

MINISTAR_TEST_CASE(test_finally_runs_on_success_and_failure) {
    auto count = std::make_shared<int>(0);
    return make_ready_future<>().finally([count] {
        ++*count;
    }).then([count] {
        return make_exception_future<>(std::runtime_error("x")).finally([count] {
            ++*count;
        });
    }).then_wrapped([count] (future<> f) {
        MINISTAR_CHECK(f.failed());
        f.ignore_ready_future();
        MINISTAR_CHECK_EQUAL(*count, 2);
    });
}

MINISTAR_TEST_CASE(test_broken_promise) {
    future<int> f;
    {
        promise<int> pr;
        f = pr.get_future();
    }
    MINISTAR_CHECK(f.failed());
    return f.then_wrapped([] (future<int> f) {
        try {
            f.get();
            MINISTAR_CHECK(false);
        } catch (const broken_promise&) {
        }
    });
}

MINISTAR_TEST_CASE(test_future_returning_continuation) {
    auto pr = std::make_shared<promise<std::string>>();
    auto f = make_ready_future<>().then([pr] {
        return pr->get_future();
    }).then([] (std::string s) {
        MINISTAR_CHECK_EQUAL(s, "hello");
    });
    pr->set_value("hello");
    return f;
}

MINISTAR_TEST_CASE(test_do_with_keeps_value_alive) {
    return do_with(std::string("value"), [] (std::string& s) {
        return make_ready_future<>().then([&s] {
            MINISTAR_CHECK_EQUAL(s, "value");
        });
    });
}

MINISTAR_TEST_CASE(test_do_with_several_values) {
    return do_with(1, std::string("two"), std::vector<int>{3}, [] (int& a, std::string& b, std::vector<int>& c) {
        MINISTAR_CHECK_EQUAL(a, 1);
        MINISTAR_CHECK_EQUAL(b, "two");
        MINISTAR_CHECK_EQUAL(c.size(), 1u);
        return make_ready_future<>();
    });
}

MINISTAR_TEST_MAIN()
