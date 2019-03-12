/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <cstdint>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <utility>

namespace ministar {

class abort_requested_exception : public std::exception {
public:
    const char* what() const noexcept override {
        return "abort requested";
    }
};

/// Lets one party ask several others to stop what they are doing.
class abort_source {
    using callbacks = std::map<uint64_t, std::function<void()>>;
    std::shared_ptr<callbacks> _subscribers = std::make_shared<callbacks>();
    uint64_t _next_id = 0;
    bool _aborted = false;
public:
    class subscription {
        std::weak_ptr<callbacks> _owner;
        uint64_t _id = 0;
    public:
        subscription() = default;
        subscription(std::weak_ptr<callbacks> owner, uint64_t id) : _owner(std::move(owner)), _id(id) {}
        subscription(subscription&& x) noexcept : _owner(std::move(x._owner)), _id(x._id) {
            x._owner.reset();
        }
        subscription& operator=(subscription&& x) noexcept {
            if (this != &x) {
                unsubscribe();
                _owner = std::move(x._owner);
                _id = x._id;
                x._owner.reset();
            }
            return *this;
        }
        ~subscription() { unsubscribe(); }
        explicit operator bool() const noexcept { return !_owner.expired(); }
        void unsubscribe() noexcept {
            if (auto o = _owner.lock()) {
                o->erase(_id);
            }
            _owner.reset();
        }
    };

    abort_source() = default;
    abort_source(const abort_source&) = delete;

    /// Returns an empty subscription if abort was already requested.
    subscription subscribe(std::function<void()> f) {
        if (_aborted) {
            return {};
        }
        auto id = _next_id++;
        _subscribers->emplace(id, std::move(f));
        return subscription(_subscribers, id);
    }

    void request_abort() {
        if (_aborted) {
            return;
        }
        _aborted = true;
        auto subs = std::exchange(*_subscribers, {});
        for (auto& [id, f] : subs) {
            f();
        }
    }

    bool abort_requested() const noexcept { return _aborted; }

    void check() const {
        if (_aborted) {
            throw abort_requested_exception();
        }
    }
};

}
