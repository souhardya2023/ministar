/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#include "test_framework.hh"

#include <ministar/http/client.hh>
#include <ministar/http/httpd.hh>
#include <ministar/http/parser.hh>
#include <ministar/http/session.hh>
#include <ministar/util/random.hh>

using namespace ministar;
using namespace ministar::http;

MINISTAR_TEST_CASE(test_parse_request_in_pieces) {
    message_parser p(message_parser::mode::request);
    std::string msg = "GET /a?b=c HTTP/1.1\r\nHost: x\r\nX-Twice: 1\r\nx-twice: 2\r\n\r\nbody";
    size_t consumed = 0;
    auto r = p.feed(std::string_view(msg).substr(0, 10), consumed);
    MINISTAR_CHECK(r == message_parser::result::need_more);
    MINISTAR_CHECK_EQUAL(consumed, 10u);
    r = p.feed(std::string_view(msg).substr(10), consumed);
    MINISTAR_CHECK(r == message_parser::result::done);
    MINISTAR_CHECK_EQUAL(std::string_view(msg).substr(10 + consumed), "body");
    MINISTAR_CHECK_EQUAL(p.method(), "GET");
    MINISTAR_CHECK_EQUAL(p.url(), "/a?b=c");
    MINISTAR_CHECK_EQUAL(p.version(), "1.1");
    MINISTAR_CHECK_EQUAL(p.headers()["host"], "x");
    MINISTAR_CHECK_EQUAL(p.headers()["X-TWICE"], "1, 2");
    return make_ready_future<>();
}

MINISTAR_TEST_CASE(test_parse_errors) {
    for (std::string bad : {"GET\r\n\r\n", "GET / FTP/1.0\r\n\r\n", "GET / HTTP/1.1\r\nBad Header: x\r\n\r\n"}) {
        message_parser p(message_parser::mode::request);
        size_t consumed = 0;
        MINISTAR_CHECK(p.feed(bad, consumed) == message_parser::result::error);
    }
    return make_ready_future<>();
}

MINISTAR_TEST_CASE(test_parse_response) {
    message_parser p(message_parser::mode::response);
    size_t consumed = 0;
    std::string msg = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n";
    MINISTAR_CHECK(p.feed(msg, consumed) == message_parser::result::done);
    MINISTAR_CHECK_EQUAL(p.status(), 404);
    return make_ready_future<>();
}

MINISTAR_TEST_CASE(test_query_parameters) {
    request req;
    req.url = "/search?q=hello+world&lang=en&empty";
    req.parse_url();
    MINISTAR_CHECK_EQUAL(req.path, "/search");
    MINISTAR_CHECK_EQUAL(req.query_parameters["q"], "hello world");
    MINISTAR_CHECK_EQUAL(req.query_parameters["lang"], "en");
    MINISTAR_CHECK_EQUAL(req.query_parameters.count("empty"), 1u);
    return make_ready_future<>();
}

MINISTAR_TEST_CASE(test_server_and_client) {
    auto server = std::make_shared<http_server>("test");
    server->get_routes().add_sync("GET", "/hello", [] (const request& req, reply& rep) {
        rep.write_body("text/plain", "hello " + req.query_parameters.at("name"));
    });
    server->get_routes().add("POST", "/echo", [] (std::unique_ptr<request> req, std::unique_ptr<reply> rep) {
        rep->write_body("application/octet-stream", req->content);
        return make_ready_future<std::unique_ptr<reply>>(std::move(rep));
    });
    auto addr = server->listen(ipv4_loopback(0));
    auto c = std::make_shared<client>(addr);
    return c->make_request(request::make("GET", "localhost", "/hello?name=ministar")).then([c] (reply rep) {
        MINISTAR_CHECK_EQUAL(rep.status_code(), 200);
        MINISTAR_CHECK_EQUAL(rep.content, "hello ministar");
        auto req = request::make("POST", "localhost", "/echo");
        req.content = std::string(10000, 'x');
        return c->make_request(std::move(req));
    }).then([c] (reply rep) {
        MINISTAR_CHECK_EQUAL(rep.content.size(), 10000u);
        return c->make_request(request::make("GET", "localhost", "/missing"));
    }).then([c] (reply rep) {
        MINISTAR_CHECK_EQUAL(rep.status_code(), 404);
        return c->make_request(request::make("DELETE", "localhost", "/hello"));
    }).then([] (reply rep) {
        MINISTAR_CHECK_EQUAL(rep.status_code(), 405);
    }).finally([server] {
        return server->stop().finally([server] {});
    });
}

MINISTAR_TEST_CASE(test_sessions) {
    session_store store;
    auto id = store.create("alice");
    MINISTAR_CHECK_EQUAL(id.size(), 32u);
    MINISTAR_CHECK(store.create("bob") != id);
    request req;
    req.headers["Cookie"] = "theme=dark; session=" + id;
    auto* s = store.find(req);
    MINISTAR_CHECK(s != nullptr);
    MINISTAR_CHECK_EQUAL(s->user, "alice");
    req.headers["Cookie"] = "session=nope";
    MINISTAR_CHECK(store.find(req) == nullptr);
    return make_ready_future<>();
}

MINISTAR_TEST_MAIN()
