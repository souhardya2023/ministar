/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2020 ministar authors (synthetic project)
 */

#include "test_framework.hh"

#include <ministar/core/loop.hh>
#include <ministar/core/sleep.hh>
#include <ministar/core/stream.hh>

using namespace ministar;
using namespace std::chrono_literals;

MINISTAR_TEST_CASE(test_stream_delivers_in_order) {
    auto s = std::make_shared<stream<int>>();
    auto got = std::make_shared<std::vector<int>>();
    auto sub = std::make_shared<subscription<int>>(s->listen([got] (int v) {
        got->push_back(v);
        return sleep(1ms);
    }));
    auto done = sub->done();
    auto i = std::make_shared<int>(0);
    return do_until([i] { return *i == 5; }, [s, i] {
        return s->produce((*i)++);
    }).then([s] {
        s->close();
    }).then([done = std::move(done)] () mutable {
        return std::move(done);
    }).then([got, sub] {
        MINISTAR_CHECK_EQUAL(got->size(), 5u);
        for (int i = 0; i < 5; ++i) {
            MINISTAR_CHECK_EQUAL((*got)[i], i);
        }
    });
}

MINISTAR_TEST_CASE(test_stream_consumer_failure) {
    auto s = std::make_shared<stream<int>>();
    auto sub = std::make_shared<subscription<int>>(s->listen([] (int) -> future<> {
        throw std::runtime_error("consumer failed");
    }));
    auto done = sub->done();
    return s->produce(1).then([done = std::move(done)] () mutable {
        return std::move(done);
    }).then_wrapped([s, sub] (future<> f) {
        MINISTAR_CHECK(f.failed());
        MINISTAR_CHECK(s->eof());
        f.ignore_ready_future();
    });
}

MINISTAR_TEST_MAIN()
