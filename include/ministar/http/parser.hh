/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#pragma once

#include <string>
#include <string_view>

#include <ministar/http/common.hh>

namespace ministar::http {

/// Incremental parser for the start line and headers of an HTTP/1.x message.
/// Feed it data as it arrives; the body is left to the caller.
class message_parser {
public:
    enum class mode { request, response };
    enum class result { need_more, done, error };
private:
    enum class state {
        start_line,
        start_line_lf,
        header_name,
        header_value,
        header_lf,
        final_lf,
        done,
        error,
    };
    mode _mode;
    state _state = state::start_line;
    std::string _start_line;
    std::string _name;
    std::string _value;
    size_t _header_bytes = 0;
    size_t _max_header_bytes;

    // Parsed start line
    std::string _method;
    std::string _url;
    std::string _version;
    int _status = 0;
    header_map _headers;
public:
    explicit message_parser(mode m, size_t max_header_bytes = 64 * 1024) noexcept
        : _mode(m), _max_header_bytes(max_header_bytes) {}

    void reset() noexcept;
    /// Consumes as much of data as belongs to the head. consumed is set to the
    /// number of bytes used.
    result feed(std::string_view data, size_t& consumed);

    const std::string& method() const noexcept { return _method; }
    const std::string& url() const noexcept { return _url; }
    const std::string& version() const noexcept { return _version; }
    int status() const noexcept { return _status; }
    header_map& headers() noexcept { return _headers; }
private:
    bool parse_start_line();
    void finish_header();
};

}
