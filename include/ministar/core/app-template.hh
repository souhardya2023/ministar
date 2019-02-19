/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <functional>

#include <ministar/core/future.hh>
#include <ministar/core/smp.hh>

namespace ministar {

/// Starts the shards, runs func on shard 0, stops everything when func's
/// future resolves and returns its value as the exit code.
int run_app(const smp_options& opts, std::function<future<int> ()> func);

inline int run_app(int argc, char** argv, std::function<future<int> ()> func) {
    return run_app(parse_smp_options(argc, argv), std::move(func));
}

}
