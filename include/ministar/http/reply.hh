/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#pragma once

#include <string>

#include <ministar/core/future.hh>
#include <ministar/core/iostream.hh>
#include <ministar/http/common.hh>

namespace ministar::http {

struct reply {
    enum class status_type {
        ok = 200,
        created = 201,
        no_content = 204,
        bad_request = 400,
        not_found = 404,
        method_not_allowed = 405,
        payload_too_large = 413,
        internal_server_error = 500,
        not_implemented = 501,
    };

    status_type status = status_type::ok;
    std::string version = "1.1";
    header_map headers;
    std::string content;

    reply& set_status(status_type s) {
        status = s;
        return *this;
    }
    reply& set_content_type(std::string_view type) {
        headers["Content-Type"] = std::string(type);
        return *this;
    }
    reply& write_body(std::string_view type, std::string body) {
        set_content_type(type);
        content = std::move(body);
        return *this;
    }
    std::string get_header(std::string_view name) const;
    int status_code() const noexcept { return int(status); }

    /// Writes the status line and the headers, Content-Length included.
    future<> write_reply_headers(output_stream& out) const;
};

std::string_view reason_phrase(reply::status_type s) noexcept;

}
