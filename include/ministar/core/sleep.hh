/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <chrono>
#include <exception>

#include <ministar/core/abort_source.hh>
#include <ministar/core/future.hh>
#include <ministar/core/timer.hh>

namespace ministar {

class sleep_aborted : public std::exception {
public:
    const char* what() const noexcept override {
        return "sleep aborted";
    }
};

future<> sleep(steady_clock_type::duration dur);

/// Like sleep(), but fails with sleep_aborted when as is aborted first.
future<> sleep_abortable(steady_clock_type::duration dur, abort_source& as);

}
