/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

// A demo HTTP server: GET /hello, POST /login (sets a session cookie) and
// GET /whoami. Runs until killed.
//
//   ./httpd_demo --port 10000

#include <ministar/core/app-template.hh>
#include <ministar/core/loop.hh>
#include <ministar/core/sleep.hh>
#include <ministar/http/httpd.hh>
#include <ministar/http/session.hh>
#include <ministar/util/log.hh>

#include <cstdlib>
#include <cstring>

using namespace ministar;
using namespace ministar::http;

static logger demo_logger("httpd_demo");

int main(int argc, char** argv) {
    uint16_t port = 10000;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--port") == 0) {
            port = std::atoi(argv[i + 1]);
        }
    }
    return run_app(argc, argv, [port] {
        auto server = std::make_shared<http_server>("demo");
        auto sessions = std::make_shared<session_store>();
        auto& r = server->get_routes();
        r.add_sync("GET", "/hello", [] (const request&, reply& rep) {
            rep.write_body("text/plain", "hello from shard 0\n");
        });
        r.add_sync("POST", "/login", [sessions] (const request& req, reply& rep) {
            auto user = req.content.empty() ? std::string("anonymous") : req.content;
            auto id = sessions->create(user);
            rep.headers["Set-Cookie"] = "session=" + id + "; HttpOnly";
            rep.write_body("text/plain", "welcome " + user + "\n");
        });
        r.add_sync("GET", "/whoami", [sessions] (const request& req, reply& rep) {
            auto* s = sessions->find(req);
            if (!s) {
                rep.set_status(reply::status_type::bad_request).write_body("text/plain", "not logged in\n");
                return;
            }
            rep.write_body("text/plain", s->user + "\n");
        });
        auto addr = server->listen(socket_address(0, port));
        demo_logger.info("listening on {}", addr);
        // Serve forever.
        return keep_doing([sessions] {
            return sleep(std::chrono::seconds(60)).then([sessions] {
                sessions->expire();
            });
        }).then([server] {
            return 0;
        });
    });
}
