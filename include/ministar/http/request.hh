/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#pragma once

#include <string>
#include <unordered_map>

#include <ministar/core/future.hh>
#include <ministar/core/iostream.hh>
#include <ministar/http/common.hh>

namespace ministar::http {

struct request {
    std::string method = "GET";
    std::string url = "/";
    std::string version = "1.1";
    header_map headers;
    std::string content;

    // Filled by parse_url()
    std::string path;
    std::unordered_map<std::string, std::string> query_parameters;

    std::string get_header(std::string_view name) const;
    bool keep_alive() const;
    void parse_url();

    static request make(std::string method, std::string host, std::string path);

    /// Writes the request line and the headers, Content-Length included.
    future<> write_request_headers(output_stream& out) const;
};

}
