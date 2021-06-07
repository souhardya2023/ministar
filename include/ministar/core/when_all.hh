/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <exception>
#include <iterator>
#include <memory>
#include <vector>

#include <ministar/core/future.hh>

namespace ministar {

/// Resolves when every future has resolved. Fails with the first exception
/// seen, but still waits for all of them.
inline future<> when_all_succeed(std::vector<future<>> futures) noexcept {
    if (futures.empty()) {
        return make_ready_future<>();
    }
    struct state {
        size_t remaining;
        std::exception_ptr ex;
        promise<> pr;
    };
    auto st = std::make_shared<state>();
    st->remaining = futures.size();
    auto ret = st->pr.get_future();
    for (auto& f : futures) {
        f.then_wrapped([st] (future<> f) {
            if (f.failed()) {
                auto ex = f.get_exception();
                if (!st->ex) {
                    st->ex = std::move(ex);
                }
            } else {
                f.ignore_ready_future();
            }
            if (--st->remaining == 0) {
                if (st->ex) {
                    st->pr.set_exception(st->ex);
                } else {
                    st->pr.set_value();
                }
            }
        }).ignore_ready_future();
    }
    return ret;
}

/// Calls func on every element at once and waits for all the results.
template <typename Iterator, typename Func>
future<> parallel_for_each(Iterator begin, Iterator end, Func&& func) noexcept {
    std::vector<future<>> futures;
    // TODO: use std::ranges::distance and a range concept when c++17 support is dropped
    using category = typename std::iterator_traits<Iterator>::iterator_category;
    if constexpr (std::is_base_of_v<std::forward_iterator_tag, category>) {
        futures.reserve(std::distance(begin, end));
    }
    for (; begin != end; ++begin) {
        auto f = futurize_invoke(func, *begin);
        if (f.available() && !f.failed()) {
            f.ignore_ready_future();
            continue;
        }
        futures.push_back(std::move(f));
    }
    return when_all_succeed(std::move(futures));
}

template <typename Container, typename Func>
future<> parallel_for_each(Container&& c, Func&& func) noexcept {
    return parallel_for_each(std::begin(c), std::end(c), std::forward<Func>(func));
}

}
