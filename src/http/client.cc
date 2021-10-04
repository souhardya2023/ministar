/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#include <ministar/http/client.hh>
#include <ministar/http/parser.hh>
#include <ministar/core/do_with.hh>
#include <ministar/core/loop.hh>
#include <ministar/net/api.hh>

#include <charconv>
#include <stdexcept>

namespace ministar::http {

namespace {

struct client_connection {
    connected_socket fd;
    input_stream in;
    output_stream out;
    message_parser parser{message_parser::mode::response};
    request req;
    reply rep;

    client_connection(connected_socket s, request r)
        : fd(std::move(s)), in(fd.input()), out(fd.output()), req(std::move(r)) {}
    client_connection(client_connection&&) = default;
};

}

future<reply> client::make_request(request req) {
    req.headers["Connection"] = "close";
    return connect(_addr).then([req = std::move(req), max = _max_content_length] (connected_socket s) mutable {
        return do_with(client_connection(std::move(s), std::move(req)), [max] (client_connection& c) {
            return c.req.write_request_headers(c.out).then([&c] {
                return c.out.write(c.req.content);
            }).then([&c] {
                return c.out.flush();
            }).then([&c] {
                return repeat([&c] {
                    return c.in.read().then([&c] (temporary_buffer<char> buf) {
                        if (buf.empty()) {
                            throw std::runtime_error("connection closed before response");
                        }
                        size_t consumed = 0;
                        auto r = c.parser.feed(buf.view(), consumed);
                        if (r == message_parser::result::error) {
                            throw std::runtime_error("malformed response");
                        }
                        if (r == message_parser::result::need_more) {
                            return stop_iteration::no;
                        }
                        buf.trim_front(consumed);
                        c.in.unread(std::move(buf));
                        return stop_iteration::yes;
                    });
                });
            }).then([&c, max] {
                c.rep.status = reply::status_type(c.parser.status());
                c.rep.version = c.parser.version();
                c.rep.headers = std::move(c.parser.headers());
                auto len_str = c.rep.get_header("Content-Length");
                size_t len = 0;
                if (!len_str.empty()) {
                    auto [ptr, ec] = std::from_chars(len_str.data(), len_str.data() + len_str.size(), len);
                    if (ec != std::errc() || len > max) {
                        throw std::runtime_error("bad Content-Length in response");
                    }
                }
                return c.in.read_exactly(len);
            }).then([&c] (temporary_buffer<char> body) {
                c.rep.content = std::string(body.view());
                return c.out.close().then([&c] {
                    return std::move(c.rep);
                });
            });
        });
    });
}

}
