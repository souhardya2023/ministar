/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#include <ministar/http/common.hh>

#include <algorithm>
#include <cctype>

namespace ministar::http {

bool case_insensitive_less::operator()(std::string_view a, std::string_view b) const noexcept {
    return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [] (char x, char y) {
        return std::tolower(static_cast<unsigned char>(x)) < std::tolower(static_cast<unsigned char>(y));
    });
}

std::string_view trim(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
        s.remove_suffix(1);
    }
    return s;
}

void append_headers(std::string& out, const header_map& headers, size_t content_length) {
    bool has_length = false;
    for (auto& [name, value] : headers) {
        if (!case_insensitive_less()(name, "Content-Length") && !case_insensitive_less()("Content-Length", name)) {
            has_length = true;
        }
        out += name;
        out += ": ";
        out += value;
        out += "\r\n";
    }
    if (!has_length) {
        out += "Content-Length: " + std::to_string(content_length) + "\r\n";
    }
}

}
