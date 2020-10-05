/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <cassert>
#include <deque>
#include <optional>

#include <ministar/core/future.hh>
#include <ministar/core/do_with.hh>
#include <ministar/core/coroutine.hh>

namespace ministar {

/// Reader/writer lock for tasks of one shard. Not thread safe: it serialises
/// continuations, not threads.
class shared_mutex {
    struct waiter {
        promise<> pr;
        bool for_write;
    };
    unsigned _readers = 0;
    bool _writer = false;
    std::deque<waiter> _waiters;
public:
    shared_mutex() = default;
    shared_mutex(const shared_mutex&) = delete;

    future<> lock_shared() {
        if (try_lock_shared()) {
            return make_ready_future<>();
        }
        _waiters.push_back(waiter{promise<>(), false});
        return _waiters.back().pr.get_future();
    }
    bool try_lock_shared() noexcept {
        if (!_writer && _waiters.empty()) {
            ++_readers;
            return true;
        }
        return false;
    }
    void unlock_shared() noexcept {
        assert(_readers > 0);
        --_readers;
        wake();
    }
    future<> lock() {
        if (try_lock()) {
            return make_ready_future<>();
        }
        _waiters.push_back(waiter{promise<>(), true});
        return _waiters.back().pr.get_future();
    }
    bool try_lock() noexcept {
        if (!_readers && !_writer && _waiters.empty()) {
            _writer = true;
            return true;
        }
        return false;
    }
    void unlock() noexcept {
        assert(_writer);
        _writer = false;
        wake();
    }
private:
    void wake() noexcept {
        while (!_waiters.empty()) {
            auto& w = _waiters.front();
            if (w.for_write) {
                if (!_readers && !_writer) {
                    _writer = true;
                    w.pr.set_value();
                    _waiters.pop_front();
                }
                break;
            }
            if (_writer) {
                break;
            }
            ++_readers;
            w.pr.set_value();
            _waiters.pop_front();
        }
    }
};

/// Runs func under a shared (read) lock and releases it when func's future
/// resolves.
template <typename Func>
futurize_t<std::invoke_result_t<Func>> with_shared(shared_mutex& sm, Func&& func) noexcept {
    auto f = std::forward<Func>(func);
    co_await sm.lock_shared();
    using result_type = typename futurize_t<std::invoke_result_t<Func>>::value_type;
    std::exception_ptr ex;
    if constexpr (std::is_void_v<result_type>) {
        try {
            co_await futurize_invoke(f);
        } catch (...) {
            ex = std::current_exception();
        }
        sm.unlock_shared();
        if (ex) {
            std::rethrow_exception(ex);
        }
    } else {
        std::optional<result_type> ret;
        try {
            ret.emplace(co_await futurize_invoke(f));
        } catch (...) {
            ex = std::current_exception();
        }
        sm.unlock_shared();
        if (ex) {
            std::rethrow_exception(ex);
        }
        co_return std::move(*ret);
    }
}

/// Runs func under the exclusive (write) lock.
template <typename Func>
futurize_t<std::invoke_result_t<Func>> with_lock(shared_mutex& sm, Func&& func) noexcept {
    auto f = std::forward<Func>(func);
    co_await sm.lock();
    using result_type = typename futurize_t<std::invoke_result_t<Func>>::value_type;
    std::exception_ptr ex;
    if constexpr (std::is_void_v<result_type>) {
        try {
            co_await futurize_invoke(f);
        } catch (...) {
            ex = std::current_exception();
        }
        sm.unlock();
        if (ex) {
            std::rethrow_exception(ex);
        }
    } else {
        std::optional<result_type> ret;
        try {
            ret.emplace(co_await futurize_invoke(f));
        } catch (...) {
            ex = std::current_exception();
        }
        sm.unlock();
        if (ex) {
            std::rethrow_exception(ex);
        }
        co_return std::move(*ret);
    }
}

}
