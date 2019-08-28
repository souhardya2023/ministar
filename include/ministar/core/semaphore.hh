/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <deque>
#include <exception>
#include <stdexcept>

#include <sys/types.h>

#include <ministar/core/future.hh>

namespace ministar {

class broken_semaphore : public std::exception {
public:
    const char* what() const noexcept override {
        return "semaphore broken";
    }
};

class semaphore {
    struct entry {
        promise<> pr;
        size_t nr;
    };
    ssize_t _count;
    std::exception_ptr _ex;
    std::deque<entry> _wait_list;
public:
    explicit semaphore(size_t count) : _count(count) {}
    semaphore(const semaphore&) = delete;

    future<> wait(size_t nr = 1) noexcept {
        if (_ex) {
            return make_exception_future<>(_ex);
        }
        // Do not jump the queue, waiters for many units would starve.
        if (_count >= ssize_t(nr) && _wait_list.empty()) {
            _count -= nr;
            return make_ready_future<>();
        }
        entry e{promise<>(), nr};
        auto f = e.pr.get_future();
        _wait_list.push_back(std::move(e));
        return f;
    }

    bool try_wait(size_t nr = 1) noexcept {
        if (_count >= ssize_t(nr) && _wait_list.empty()) {
            _count -= nr;
            return true;
        }
        return false;
    }

    void signal(size_t nr = 1) noexcept {
        if (_ex) {
            return;
        }
        _count += nr;
        while (!_wait_list.empty() && _count >= ssize_t(_wait_list.front().nr)) {
            auto& e = _wait_list.front();
            _count -= e.nr;
            e.pr.set_value();
            _wait_list.pop_front();
        }
    }

    void broken(std::exception_ptr ex = std::make_exception_ptr(broken_semaphore())) noexcept {
        _ex = ex;
        _count = 0;
        while (!_wait_list.empty()) {
            _wait_list.front().pr.set_exception(_ex);
            _wait_list.pop_front();
        }
    }

    size_t available_units() const noexcept { return _count > 0 ? _count : 0; }
    size_t waiters() const noexcept { return _wait_list.size(); }
};

template <typename Func>
auto with_semaphore(semaphore& sem, size_t units, Func&& func) noexcept {
    return sem.wait(units).then([&sem, units, func = std::forward<Func>(func)] () mutable {
        return futurize_invoke(func).finally([&sem, units] {
            sem.signal(units);
        });
    });
}

}
