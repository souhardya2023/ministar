/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <chrono>
#include <functional>
#include <map>
#include <optional>

namespace ministar {

using steady_clock_type = std::chrono::steady_clock;

class reactor;

class timer {
public:
    using clock = steady_clock_type;
    using time_point = clock::time_point;
    using duration = clock::duration;
private:
    std::function<void()> _callback;
    time_point _expiry{};
    std::optional<duration> _period;
    bool _armed = false;
    std::multimap<time_point, timer*>::iterator _link;
public:
    timer() = default;
    explicit timer(std::function<void()> callback) : _callback(std::move(callback)) {}
    timer(const timer&) = delete;
    timer& operator=(const timer&) = delete;
    ~timer();

    void set_callback(std::function<void()> callback) { _callback = std::move(callback); }
    void arm(time_point until, std::optional<duration> period = {});
    void arm(duration delta) { arm(clock::now() + delta); }
    void arm_periodic(duration delta) { arm(clock::now() + delta, delta); }
    void rearm(time_point until, std::optional<duration> period = {}) {
        cancel();
        arm(until, period);
    }
    bool cancel() noexcept;
    bool armed() const noexcept { return _armed; }
    time_point get_timeout() const noexcept { return _expiry; }

    friend class reactor;
};

}
