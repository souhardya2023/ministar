/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#include <ministar/http/reply.hh>

namespace ministar::http {

std::string_view reason_phrase(reply::status_type s) noexcept {
    switch (s) {
    case reply::status_type::ok: return "OK";
    case reply::status_type::created: return "Created";
    case reply::status_type::no_content: return "No Content";
    case reply::status_type::bad_request: return "Bad Request";
    case reply::status_type::not_found: return "Not Found";
    case reply::status_type::method_not_allowed: return "Method Not Allowed";
    case reply::status_type::payload_too_large: return "Payload Too Large";
    case reply::status_type::internal_server_error: return "Internal Server Error";
    case reply::status_type::not_implemented: return "Not Implemented";
    }
    return "Unknown";
}

std::string reply::get_header(std::string_view name) const {
    auto it = headers.find(name);
    return it == headers.end() ? std::string() : it->second;
}

future<> reply::write_reply_headers(output_stream& out) const {
    std::string head;
    head.reserve(256);
    head += "HTTP/" + version + " " + std::to_string(status_code()) + " ";
    head += reason_phrase(status);
    head += "\r\n";
    bool has_length = false;
    for (auto& [name, value] : headers) {
        if (case_insensitive_less()(name, "Content-Length") == case_insensitive_less()("Content-Length", name)) {
            has_length = true;
        }
        head += name;
        head += ": ";
        head += value;
        head += "\r\n";
    }
    if (!has_length) {
        head += "Content-Length: " + std::to_string(content.size()) + "\r\n";
    }
    head += "\r\n";
    return out.write(head);
}

}
