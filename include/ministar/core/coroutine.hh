/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2020 ministar authors (synthetic project)
 */

#pragma once

#include <ministar/core/future.hh>
#include <ministar/util/std-compat.hh>

#ifndef __cpp_impl_coroutine
#error "ministar requires C++20 coroutine support"
#endif

#include <coroutine>
#include <exception>

namespace ministar {

namespace internal {

class coroutine_resume_task final : public task {
    std::coroutine_handle<> _handle;
public:
    explicit coroutine_resume_task(std::coroutine_handle<> h) noexcept : _handle(h) {}
    void run_and_dispose() noexcept override {
        auto h = _handle;
        delete this;
        h.resume();
    }
};

template <typename T>
class coroutine_promise_base {
protected:
    promise<T> _promise;
    compat::source_location _created_at = MINISTAR_CORO_SOURCE_LOCATION();
public:
    future<T> get_return_object() noexcept {
        return _promise.get_future();
    }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void unhandled_exception() noexcept {
        _promise.set_exception(std::current_exception());
    }
    void set_exception(std::exception_ptr ex) noexcept {
        _promise.set_exception(std::move(ex));
    }
    const compat::source_location& created_at() const noexcept {
        return _created_at;
    }
};

template <typename T>
class coroutine_promise : public coroutine_promise_base<T> {
public:
    template <typename U>
    void return_value(U&& value) {
        this->_promise.set_value(std::forward<U>(value));
    }
};

template <>
class coroutine_promise<void> : public coroutine_promise_base<void> {
public:
    void return_void() noexcept {
        _promise.set_value();
    }
};

template <typename T>
class future_awaiter {
    future<T> _future;
public:
    explicit future_awaiter(future<T>&& f) noexcept : _future(std::move(f)) {}
    future_awaiter(const future_awaiter&) = delete;

    bool await_ready() const noexcept {
        return _future.available();
    }
    void await_suspend(std::coroutine_handle<> h) noexcept {
        _future.set_continuation(new coroutine_resume_task(h));
    }
    auto await_resume() {
        if constexpr (std::is_void_v<T>) {
            _future.get();
        } else {
            return _future.get();
        }
    }
};

} // namespace internal

template <typename T>
auto operator co_await(future<T>&& f) noexcept {
    return internal::future_awaiter<T>(std::move(f));
}

namespace coroutine {

/// co_await return_exception(ex) fails the coroutine's future with ex without
/// throwing it, which is much cheaper than throw.
class return_exception {
    std::exception_ptr _ex;
public:
    explicit return_exception(std::exception_ptr ex) noexcept : _ex(std::move(ex)) {}
    template <typename Exception>
    explicit return_exception(Exception&& e) noexcept : _ex(std::make_exception_ptr(std::forward<Exception>(e))) {}

    bool await_ready() const noexcept { return false; }
    template <typename Promise>
    void await_suspend(std::coroutine_handle<Promise> h) noexcept {
        h.promise().set_exception(std::move(_ex));
#if defined(__GNUC__) && !defined(__clang__)
        schedule(make_task([h] () mutable {
            h.destroy();
        }));
#else
        h.destroy();
#endif
    }
    void await_resume() noexcept {}
};

/// Gives the reactor a chance to run other tasks when the task quota is
/// used up. Cheap when there is nothing else to do.
class maybe_yield {
public:
    bool await_ready() const noexcept;
    void await_suspend(std::coroutine_handle<> h) noexcept;
    void await_resume() noexcept {}
};

} // namespace coroutine

} // namespace ministar

template <typename T, typename... Args>
struct std::coroutine_traits<ministar::future<T>, Args...> {
    using promise_type = ministar::internal::coroutine_promise<T>;
};

