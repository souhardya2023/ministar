/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#pragma once

#include <functional>
#include <utility>

namespace ministar::coroutine {

/// Wraps a lambda coroutine that is passed to then() or another continuation,
/// so that the lambda object (and its captures) stays where the caller put it
/// instead of being moved into the continuation and destroyed when the
/// continuation returns, which is before the coroutine is done.
///
/// The caller must make sure the lambda outlives the coroutine; normally this
/// means co_await-ing the result in the same coroutine. See
/// doc/lambda-coroutines.md.
template <typename Func>
class lambda {
    Func* _func;
public:
    explicit lambda(Func&& func) noexcept : _func(&func) {}

    template <typename... Args>
    decltype(auto) operator()(Args&&... args) const {
        return std::invoke(*_func, std::forward<Args>(args)...);
    }
};

}
