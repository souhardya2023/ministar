/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <cassert>
#include <exception>
#include <optional>

#include <ministar/core/future.hh>

namespace ministar {

class gate_closed_exception : public std::exception {
public:
    const char* what() const noexcept override {
        return "gate closed";
    }
};

/// Tracks background work so that shutdown can wait for it.
class gate {
    size_t _count = 0;
    std::optional<promise<>> _stopped;
public:
    gate() = default;
    gate(const gate&) = delete;
    ~gate() {
        assert(!_count && "gate destroyed with outstanding requests");
    }

    void enter() {
        if (_stopped) {
            throw gate_closed_exception();
        }
        ++_count;
    }
    bool try_enter() noexcept {
        if (_stopped) {
            return false;
        }
        ++_count;
        return true;
    }
    void leave() noexcept {
        --_count;
        if (!_count && _stopped) {
            _stopped->set_value();
        }
    }
    void check() const {
        if (_stopped) {
            throw gate_closed_exception();
        }
    }
    /// Stops new entries and resolves once every entered request has left.
    future<> close() noexcept {
        assert(!_stopped && "gate closed twice");
        _stopped.emplace();
        auto f = _stopped->get_future();
        if (!_count) {
            _stopped->set_value();
        }
        return f;
    }
    size_t get_count() const noexcept { return _count; }
    bool is_closed() const noexcept { return bool(_stopped); }
};

template <typename Func>
auto with_gate(gate& g, Func&& func) {
    g.enter();
    return futurize_invoke(std::forward<Func>(func)).finally([&g] {
        g.leave();
    });
}

}
