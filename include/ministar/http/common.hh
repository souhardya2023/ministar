/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#pragma once

#include <map>
#include <string>
#include <string_view>

namespace ministar::http {

struct case_insensitive_less {
    bool operator()(std::string_view a, std::string_view b) const noexcept;
    using is_transparent = void;
};

using header_map = std::map<std::string, std::string, case_insensitive_less>;

std::string_view trim(std::string_view s) noexcept;

// Appends "Name: value" lines, and Content-Length unless already there.
void append_headers(std::string& out, const header_map& headers, size_t content_length);

}
