/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#include <ministar/http/request.hh>

#include <cctype>

namespace ministar::http {

namespace {

int hex_value(char c) noexcept {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

// Decodes %XX and '+'. Bad escapes are kept as they are.
std::string url_decode(std::string_view in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        char c = in[i];
        if (c == '+') {
            out += ' ';
        } else if (c == '%' && i + 2 < in.size() && hex_value(in[i + 1]) >= 0 && hex_value(in[i + 2]) >= 0) {
            out += char(hex_value(in[i + 1]) * 16 + hex_value(in[i + 2]));
            i += 2;
        } else {
            out += c;
        }
    }
    return out;
}

}

std::string request::get_header(std::string_view name) const {
    auto it = headers.find(name);
    return it == headers.end() ? std::string() : it->second;
}

bool request::keep_alive() const {
    auto conn = get_header("Connection");
    if (version == "1.0") {
        return !case_insensitive_less()(conn, "keep-alive") && !case_insensitive_less()("keep-alive", conn);
    }
    return case_insensitive_less()(conn, "close") || case_insensitive_less()("close", conn);
}

void request::parse_url() {
    auto q = url.find('?');
    path = url_decode(std::string_view(url).substr(0, q));
    query_parameters.clear();
    if (q == std::string::npos) {
        return;
    }
    std::string_view rest = std::string_view(url).substr(q + 1);
    while (!rest.empty()) {
        auto amp = rest.find('&');
        auto pair = rest.substr(0, amp);
        auto eq = pair.find('=');
        if (eq == std::string_view::npos) {
            query_parameters[url_decode(pair)] = "";
        } else {
            query_parameters[url_decode(pair.substr(0, eq))] = url_decode(pair.substr(eq + 1));
        }
        if (amp == std::string_view::npos) {
            break;
        }
        rest.remove_prefix(amp + 1);
    }
}

request request::make(std::string method, std::string host, std::string path) {
    request req;
    req.method = std::move(method);
    req.url = std::move(path);
    req.headers["Host"] = std::move(host);
    req.parse_url();
    return req;
}

future<> request::write_request_headers(output_stream& out) const {
    std::string head;
    head.reserve(256);
    head += method + " " + url + " HTTP/" + version + "\r\n";
    if (version == "1.1" && headers.find("Host") == headers.end()) {
        head += "Host: localhost\r\n";
    }
    // FIXME -- generalize with reply::write_reply_headers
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
    if (!has_length && (!content.empty() || method == "POST" || method == "PUT")) {
        head += "Content-Length: " + std::to_string(content.size()) + "\r\n";
    }
    head += "\r\n";
    return out.write(head);
}

}
