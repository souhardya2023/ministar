/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <atomic>
#include <exception>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>

namespace ministar {

enum class log_level {
    error,
    warn,
    info,
    debug,
    trace,
};

std::ostream& operator<<(std::ostream& out, const std::exception_ptr& ex);

namespace internal {

inline void format_to(std::ostream& out, std::string_view fmt) {
    out << fmt;
}

// A tiny subset of fmt: every "{}" is replaced by the next argument.
template <typename Arg, typename... Rest>
void format_to(std::ostream& out, std::string_view fmt, Arg&& arg, Rest&&... rest) {
    auto pos = fmt.find("{}");
    if (pos == std::string_view::npos) {
        out << fmt;
        return;
    }
    out << fmt.substr(0, pos) << std::forward<Arg>(arg);
    format_to(out, fmt.substr(pos + 2), std::forward<Rest>(rest)...);
}

}

template <typename... A>
std::string format(std::string_view fmt, A&&... a) {
    std::ostringstream out;
    internal::format_to(out, fmt, std::forward<A>(a)...);
    return out.str();
}

class logger {
    std::string _name;
    std::atomic<log_level> _level{log_level::info};
public:
    explicit logger(std::string name);
    logger(const logger&) = delete;

    const std::string& name() const noexcept { return _name; }
    void set_level(log_level l) noexcept { _level.store(l, std::memory_order_relaxed); }
    bool is_enabled(log_level l) const noexcept {
        return l <= _level.load(std::memory_order_relaxed);
    }

    template <typename... A>
    void log(log_level l, std::string_view fmt, A&&... a) {
        if (is_enabled(l)) {
            write(l, format(fmt, std::forward<A>(a)...));
        }
    }
    template <typename... A>
    void error(std::string_view fmt, A&&... a) { log(log_level::error, fmt, std::forward<A>(a)...); }
    template <typename... A>
    void warn(std::string_view fmt, A&&... a) { log(log_level::warn, fmt, std::forward<A>(a)...); }
    template <typename... A>
    void info(std::string_view fmt, A&&... a) { log(log_level::info, fmt, std::forward<A>(a)...); }
    template <typename... A>
    void debug(std::string_view fmt, A&&... a) { log(log_level::debug, fmt, std::forward<A>(a)...); }
    template <typename... A>
    void trace(std::string_view fmt, A&&... a) { log(log_level::trace, fmt, std::forward<A>(a)...); }

private:
    void write(log_level l, const std::string& msg);
};

// Sets the level of every logger created so far and of those created later.
void set_global_log_level(log_level l);

}
