/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <iterator>

#include <ministar/core/future.hh>

namespace ministar {

enum class stop_iteration { no, yes };

/// Calls action until it returns stop_iteration::yes (or a future of it).
template <typename AsyncAction>
future<> repeat(AsyncAction action) noexcept {
    using futurator = futurize<std::invoke_result_t<AsyncAction&>>;
    // A long run of ready futures would recurse forever, so give the reactor
    // a chance to run other tasks after a few of them.
    for (unsigned i = 0; i < 64; ++i) {
        auto f = futurator::invoke(action);
        if (!f.available()) {
            return f.then([action = std::move(action)] (stop_iteration stop) mutable {
                if (stop == stop_iteration::yes) {
                    return make_ready_future<>();
                }
                return repeat(std::move(action));
            });
        }
        if (f.failed()) {
            return make_exception_future<>(f.get_exception());
        }
        if (f.get() == stop_iteration::yes) {
            return make_ready_future<>();
        }
    }
    promise<> pr;
    auto ret = pr.get_future();
    schedule(make_task([action = std::move(action), pr = std::move(pr)] () mutable {
        repeat(std::move(action)).forward_to(std::move(pr));
    }));
    return ret;
}

/// Calls action until stop_cond() returns true.
template <typename AsyncAction, typename StopCondition>
future<> do_until(StopCondition stop_cond, AsyncAction action) noexcept {
    return repeat([stop_cond = std::move(stop_cond), action = std::move(action)] () mutable {
        if (stop_cond()) {
            return make_ready_future<stop_iteration>(stop_iteration::yes);
        }
        return futurize_invoke(action).then([] {
            return stop_iteration::no;
        });
    });
}

/// Calls action forever, or until it fails.
template <typename AsyncAction>
future<> keep_doing(AsyncAction action) noexcept {
    return repeat([action = std::move(action)] () mutable {
        return futurize_invoke(action).then([] {
            return stop_iteration::no;
        });
    });
}

/// Calls action on every element, one after the other.
template <typename Iterator, typename AsyncAction>
future<> do_for_each(Iterator begin, Iterator end, AsyncAction action) noexcept {
    return repeat([begin, end, action = std::move(action)] () mutable {
        if (begin == end) {
            return make_ready_future<stop_iteration>(stop_iteration::yes);
        }
        return futurize_invoke(action, *begin++).then([] {
            return stop_iteration::no;
        });
    });
}

template <typename Container, typename AsyncAction>
future<> do_for_each(Container& c, AsyncAction action) noexcept {
    return do_for_each(std::begin(c), std::end(c), std::move(action));
}

}
