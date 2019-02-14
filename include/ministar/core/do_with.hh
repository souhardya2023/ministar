/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <memory>
#include <tuple>
#include <utility>

#include <ministar/core/future.hh>

namespace ministar {

/// Keeps value alive until the future returned by func resolves, and passes
/// func a reference to it.
template <typename T, typename Func>
auto do_with(T&& rvalue, Func&& func) noexcept {
    using value_type = std::decay_t<T>;
    using result = std::invoke_result_t<Func, value_type&>;
    std::unique_ptr<value_type> holder;
    try {
        holder = std::make_unique<value_type>(std::forward<T>(rvalue));
    } catch (...) {
        return futurize_t<result>(make_exception_future<typename futurize_t<result>::value_type>(std::current_exception()));
    }
    auto& ref = *holder;
    auto fut = futurize<result>::invoke(std::forward<Func>(func), ref);
    return fut.finally([holder = std::move(holder)] {});
}


}
