/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include "test_framework.hh"

#include <ministar/core/gate.hh>
#include <ministar/core/semaphore.hh>
#include <ministar/core/sleep.hh>
#include <ministar/core/when_all.hh>
#include <ministar/core/shared_mutex.hh>

using namespace ministar;
using namespace std::chrono_literals;

MINISTAR_TEST_CASE(test_semaphore_waits) {
    auto sem = std::make_shared<semaphore>(0);
    auto f = sem->wait(2);
    MINISTAR_CHECK(!f.available());
    sem->signal(1);
    MINISTAR_CHECK(!f.available());
    sem->signal(1);
    return f.finally([sem] {});
}

MINISTAR_TEST_CASE(test_semaphore_broken) {
    auto sem = std::make_shared<semaphore>(0);
    auto f = sem->wait();
    sem->broken();
    return f.then_wrapped([sem] (future<> f) {
        MINISTAR_CHECK(f.failed());
        f.ignore_ready_future();
    });
}

MINISTAR_TEST_CASE(test_gate_close_waits) {
    auto g = std::make_shared<gate>();
    auto done = std::make_shared<bool>(false);
    auto f = with_gate(*g, [done] {
        return sleep(5ms).then([done] { *done = true; });
    });
    return g->close().then([g, done, f = std::move(f)] () mutable {
        MINISTAR_CHECK(*done);
        MINISTAR_CHECK(g->is_closed());
        return std::move(f);
    });
}

MINISTAR_TEST_CASE(test_gate_rejects_after_close) {
    auto g = std::make_shared<gate>();
    return g->close().then([g] {
        try {
            g->enter();
            MINISTAR_CHECK(false);
        } catch (const gate_closed_exception&) {
        }
    });
}

MINISTAR_TEST_CASE(test_when_all_succeed) {
    std::vector<future<>> v;
    auto n = std::make_shared<int>(0);
    for (int i = 0; i < 5; ++i) {
        v.push_back(sleep(1ms).then([n] { ++*n; }));
    }
    return when_all_succeed(std::move(v)).then([n] {
        MINISTAR_CHECK_EQUAL(*n, 5);
    });
}

MINISTAR_TEST_CASE(test_shared_mutex_readers_then_writer) {
    auto sm = std::make_shared<shared_mutex>();
    auto log = std::make_shared<std::vector<std::string>>();
    std::vector<future<>> v;
    v.push_back(with_shared(*sm, [log] {
        return sleep(2ms).then([log] { log->push_back("r1"); });
    }));
    v.push_back(with_lock(*sm, [log] {
        log->push_back("w");
    }));
    v.push_back(with_shared(*sm, [log] {
        log->push_back("r2");
    }));
    return when_all_succeed(std::move(v)).then([sm, log] {
        MINISTAR_CHECK_EQUAL(log->size(), 3u);
        MINISTAR_CHECK_EQUAL((*log)[0], "r1");
        MINISTAR_CHECK_EQUAL((*log)[1], "w");
        MINISTAR_CHECK_EQUAL((*log)[2], "r2");
    });
}

MINISTAR_TEST_CASE(test_shared_mutex_func_outlives_continuation) {
    // The function's captures must stay valid until its future resolves.
    auto sm = std::make_shared<shared_mutex>();
    return with_lock(*sm, [s = std::string("still here")] {
        return sleep(1ms).then([&s] {
            MINISTAR_CHECK_EQUAL(s, "still here");
        });
    }).finally([sm] {});
}

MINISTAR_TEST_CASE(test_parallel_for_each) {
    auto sum = std::make_shared<int>(0);
    std::vector<int> v{1, 2, 3, 4, 5};
    return parallel_for_each(v, [sum] (int x) {
        return sleep(std::chrono::milliseconds(x)).then([sum, x] { *sum += x; });
    }).then([sum] {
        MINISTAR_CHECK_EQUAL(*sum, 15);
    });
}

MINISTAR_TEST_MAIN()
