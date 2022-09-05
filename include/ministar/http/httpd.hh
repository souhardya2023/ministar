/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include <ministar/core/future.hh>
#include <ministar/core/gate.hh>
#include <ministar/http/parser.hh>
#include <ministar/http/reply.hh>
#include <ministar/http/request.hh>
#include <ministar/net/api.hh>

namespace ministar::http {

using handler = std::function<future<std::unique_ptr<reply>> (std::unique_ptr<request>, std::unique_ptr<reply>)>;

class routes {
    std::unordered_map<std::string, std::map<std::string, handler>> _routes;
public:
    routes& add(std::string method, std::string path, handler h);
    // Convenience for handlers that do not need to wait for anything.
    routes& add_sync(std::string method, std::string path, std::function<void (const request&, reply&)> f);
    future<std::unique_ptr<reply>> handle(std::unique_ptr<request> req);
};

class http_server;

class connection {
    http_server& _server;
    connected_socket _fd;
    socket_address _remote;
    input_stream _read_buf;
    output_stream _write_buf;
    message_parser _parser{message_parser::mode::request};
    bool _done = false;
public:
    connection(http_server& server, connected_socket fd, socket_address remote);
    ~connection();
    future<> process();
    void shutdown();
private:
    future<std::unique_ptr<request>> read_one();
    future<std::unique_ptr<request>> read_body(std::unique_ptr<request> req);
    future<> write_reply(std::unique_ptr<reply> rep);
};

class http_server {
    std::string _name;
    routes _routes;
    std::vector<server_socket> _listeners;
    std::vector<future<>> _accept_loops;
    std::set<connection*> _connections;
    gate _task_gate;
    uint64_t _requests_served = 0;
    uint64_t _connections_accepted = 0;
    size_t _max_content_length = 1024 * 1024;
    size_t _max_connections = 10000;
    bool _stopping = false;
public:
    explicit http_server(std::string name) : _name(std::move(name)) {}

    routes& get_routes() noexcept { return _routes; }
    void set_max_content_length(size_t len) noexcept { _max_content_length = len; }
    size_t max_content_length() const noexcept { return _max_content_length; }

    /// Starts accepting on sa. Returns the address actually bound.
    socket_address listen(socket_address sa, listen_options opts = {});
    future<> stop();

    uint64_t requests_served() const noexcept { return _requests_served; }
    uint64_t connections_accepted() const noexcept { return _connections_accepted; }
    size_t current_connections() const noexcept { return _connections.size(); }
private:
    future<> do_accepts(size_t which);
    friend class connection;
};

}
