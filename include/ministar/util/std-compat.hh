/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2020 ministar authors (synthetic project)
 */

#pragma once

// Small shims so the same code builds as C++17 and C++20.

#if __has_include(<source_location>)
#include <source_location>
#endif

namespace ministar::compat {

#if defined(__cpp_lib_source_location)
using source_location = std::source_location;
#else
struct source_location {
    static constexpr source_location current() noexcept { return {}; }
    constexpr const char* file_name() const noexcept { return "unknown"; }
    constexpr const char* function_name() const noexcept { return "unknown"; }
    constexpr unsigned line() const noexcept { return 0; }
};
#endif

}

// GCC Workaround: Strip source_location to prevent ICE during RTL expansion.
// The ICE only shows up with -O2 and coroutines, see issues/0031.md.
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ < 14
#define MINISTAR_CORO_SOURCE_LOCATION() ::ministar::compat::source_location{}
#else
#define MINISTAR_CORO_SOURCE_LOCATION() ::ministar::compat::source_location::current()
#endif
