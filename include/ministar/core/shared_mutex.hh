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
    // FIXME: use a coroutine when c++17 support is dropped
    return do_with(std::forward<Func>(func), [&sm] (std::decay_t<Func>& func) {
        return sm.lock_shared().then([&sm, &func] {
            return futurize_invoke(func).finally([&sm] {
                sm.unlock_shared();
            });
        });
    });
}

/// Runs func under the exclusive (write) lock.
template <typename Func>
futurize_t<std::invoke_result_t<Func>> with_lock(shared_mutex& sm, Func&& func) noexcept {
    // FIXME: use a coroutine when c++17 support is dropped
    return do_with(std::forward<Func>(func), [&sm] (std::decay_t<Func>& func) {
        return sm.lock().then([&sm, &func] {
            return futurize_invoke(func).finally([&sm] {
                sm.unlock();
            });
        });
    });
}

}
