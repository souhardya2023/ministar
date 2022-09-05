/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#include <ministar/http/parser.hh>

#include <charconv>

namespace ministar::http {

void message_parser::reset() noexcept {
    _state = state::start_line;
    _start_line.clear();
    _name.clear();
    _value.clear();
    _header_bytes = 0;
    _method.clear();
    _url.clear();
    _version.clear();
    _status = 0;
    _headers.clear();
}

bool message_parser::parse_start_line() {
    std::string_view line = _start_line;
    auto sp1 = line.find(' ');
    if (sp1 == std::string_view::npos) {
        return false;
    }
    if (_mode == mode::request) {
        auto sp2 = line.find(' ', sp1 + 1);
        if (sp2 == std::string_view::npos) {
            return false;
        }
        _method = line.substr(0, sp1);
        _url = line.substr(sp1 + 1, sp2 - sp1 - 1);
        auto proto = line.substr(sp2 + 1);
        if (proto.substr(0, 5) != "HTTP/") {
            return false;
        }
        _version = proto.substr(5);
        return !_method.empty() && !_url.empty();
    }
    auto proto = line.substr(0, sp1);
    if (proto.substr(0, 5) != "HTTP/") {
        return false;
    }
    _version = proto.substr(5);
    auto code = line.substr(sp1 + 1, 3);
    auto [ptr, ec] = std::from_chars(code.data(), code.data() + code.size(), _status);
    return ec == std::errc() && ptr == code.data() + code.size();
}

void message_parser::finish_header() {
    auto value = std::string(trim(_value));
    auto it = _headers.find(_name);
    if (it != _headers.end()) {
        // Repeated headers are folded into one, comma separated (RFC 7230 3.2.2)
        it->second += ", " + value;
    } else {
        _headers.emplace(std::move(_name), std::move(value));
    }
    _name.clear();
    _value.clear();
}

message_parser::result message_parser::feed(std::string_view data, size_t& consumed) {
    size_t i = 0;
    while (i < data.size() && _state != state::done && _state != state::error) {
        char c = data[i++];
        if (++_header_bytes > _max_header_bytes) {
            _state = state::error;
            break;
        }
        switch (_state) {
        case state::start_line:
            if (c == '\r') {
                _state = state::start_line_lf;
            } else if (c == '\n') {
                _state = parse_start_line() ? state::header_name : state::error;
            } else {
                _start_line += c;
            }
            break;
        case state::start_line_lf:
            _state = (c == '\n' && parse_start_line()) ? state::header_name : state::error;
            break;
        case state::header_name:
            if (c == '\r' && _name.empty()) {
                _state = state::final_lf;
            } else if (c == '\n' && _name.empty()) {
                _state = state::done;
            } else if (c == ':') {
                _state = _name.empty() ? state::error : state::header_value;
            } else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                _state = state::error;
            } else {
                _name += c;
            }
            break;
        case state::header_value:
            if (c == '\r') {
                _state = state::header_lf;
            } else if (c == '\n') {
                finish_header();
                _state = state::header_name;
            } else {
                _value += c;
            }
            break;
        case state::header_lf:
            if (c == '\n') {
                finish_header();
                _state = state::header_name;
            } else {
                _state = state::error;
            }
            break;
        case state::final_lf:
            _state = c == '\n' ? state::done : state::error;
            break;
        case state::done:
        case state::error:
            break;
        }
    }
    consumed = i;
    switch (_state) {
    case state::done:
        return result::done;
    case state::error:
        return result::error;
    default:
        return result::need_more;
    }
}

}
