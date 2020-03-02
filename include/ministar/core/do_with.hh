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

namespace internal {

template <typename Tuple, size_t... I>
auto do_with_impl(std::index_sequence<I...>, Tuple&& all) {
    using holder_type = std::tuple<std::decay_t<std::tuple_element_t<I, Tuple>>...>;
    auto holder = std::make_unique<holder_type>(std::forward<std::tuple_element_t<I, Tuple>>(std::get<I>(all))...);
    auto&& func = std::get<sizeof...(I)>(all);
    using result = std::invoke_result_t<decltype(func), std::tuple_element_t<I, holder_type>&...>;
    auto fut = futurize<result>::invoke(func, std::get<I>(*holder)...);
    return fut.finally([holder = std::move(holder)] {});
}

}

/// do_with() for several values: the last argument is the function.
template <typename T1, typename T2, typename T3, typename... More>
auto do_with(T1&& rv1, T2&& rv2, T3&& rv3, More&&... more) noexcept {
    auto all = std::forward_as_tuple(std::forward<T1>(rv1), std::forward<T2>(rv2), std::forward<T3>(rv3), std::forward<More>(more)...);
    constexpr size_t nr_values = std::tuple_size_v<decltype(all)> - 1;
    return internal::do_with_impl(std::make_index_sequence<nr_values>(), std::move(all));
}

}
