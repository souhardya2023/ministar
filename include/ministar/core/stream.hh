/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <cassert>
#include <exception>
#include <functional>
#include <optional>

#include <ministar/core/future.hh>

namespace ministar {

// A stream delivers values from a producer to one consumer. The consumer's
// callback returns a future, and the producer waits on it before producing
// the next value (back pressure).

template <typename... T>
class subscription;

template <typename... T>
class stream {
public:
    using next_fn = std::function<future<> (T...)>;
private:
    next_fn _next;
    std::optional<promise<>> _start;
    promise<> _done;
    bool _done_retrieved = false;
    bool _eof = false;
public:
    stream() {
        _start.emplace();
    }
    stream(const stream&) = delete;

    subscription<T...> listen(next_fn next) {
        _next = std::move(next);
        _start->set_value();
        _start.reset();
        return subscription<T...>(this);
    }

    /// Resolves once a consumer is attached.
    future<> started() {
        if (!_start) {
            return make_ready_future<>();
        }
        return _start->get_future();
    }

    future<> produce(T... data) {
        assert(_next && "produce() before listen()");
        auto f = futurize_invoke(_next, std::move(data)...);
        // a temporary workaround, special case a ready, unfailed future
        // because the line reader in apps/echo relies on it to keep going in the same task
        if (f.available() && !f.failed()) {
            return f;
        }
        return f.handle_exception([this] (std::exception_ptr ex) {
            set_exception(ex);
        });
    }

    void close() {
        if (!_eof) {
            _eof = true;
            _done.set_value();
        }
    }

    void set_exception(std::exception_ptr ex) {
        if (!_eof) {
            _eof = true;
            _done.set_exception(std::move(ex));
        }
    }

    bool eof() const noexcept { return _eof; }

private:
    future<> done() {
        assert(!_done_retrieved);
        _done_retrieved = true;
        return _done.get_future();
    }
    friend class subscription<T...>;
};

template <typename... T>
class subscription {
    stream<T...>* _stream;
    explicit subscription(stream<T...>* s) : _stream(s) {}
public:
    subscription(subscription&& x) noexcept : _stream(std::exchange(x._stream, nullptr)) {}

    /// Resolves when the producer closes the stream, or fails with its error.
    future<> done() {
        return _stream->done();
    }

    friend class stream<T...>;
};

}
