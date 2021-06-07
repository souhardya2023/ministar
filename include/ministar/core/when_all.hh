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
#include <concepts>
#include <ranges>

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
template <std::ranges::range Range, typename Func>
requires std::invocable<Func&, std::ranges::range_reference_t<Range>>
future<> parallel_for_each(Range&& range, Func&& func) noexcept {
    std::vector<future<>> futures;
    if constexpr (std::ranges::sized_range<Range>) {
        futures.reserve(std::ranges::size(range));
    }
    for (auto&& elem : range) {
        auto f = futurize_invoke(func, std::forward<decltype(elem)>(elem));
        if (f.available() && !f.failed()) {
            f.ignore_ready_future();
            continue;
        }
        futures.push_back(std::move(f));
    }
    return when_all_succeed(std::move(futures));
}

template <std::input_iterator Iterator, std::sentinel_for<Iterator> Sentinel, typename Func>
future<> parallel_for_each(Iterator begin, Sentinel end, Func&& func) noexcept {
    return parallel_for_each(std::ranges::subrange(begin, end), std::forward<Func>(func));
}

}
