/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <memory>

#include <ministar/core/future.hh>
#include <ministar/core/iostream.hh>
#include <ministar/net/socket_address.hh>

namespace ministar {

class connected_socket_impl {
public:
    virtual ~connected_socket_impl() = default;
    virtual std::unique_ptr<data_source_impl> source() = 0;
    virtual std::unique_ptr<data_sink_impl> sink() = 0;
    virtual void shutdown_input() = 0;
    virtual void shutdown_output() = 0;
    virtual void set_nodelay(bool nodelay) = 0;
    virtual bool get_nodelay() const = 0;
    virtual void set_keepalive(bool keepalive) = 0;
    virtual bool get_keepalive() const = 0;
    virtual socket_address local_address() const = 0;
};

/// A TCP connection. Reading and writing go through the streams it hands out.
class connected_socket {
    std::unique_ptr<connected_socket_impl> _impl;
public:
    connected_socket() = default;
    explicit connected_socket(std::unique_ptr<connected_socket_impl> impl) noexcept : _impl(std::move(impl)) {}
    connected_socket(connected_socket&&) noexcept = default;
    connected_socket& operator=(connected_socket&&) noexcept = default;

    explicit operator bool() const noexcept { return bool(_impl); }

    input_stream input() { return input_stream(_impl->source()); }
    output_stream output(size_t buffer_size = 8192) { return output_stream(_impl->sink(), buffer_size); }
    void shutdown_input() { _impl->shutdown_input(); }
    void shutdown_output() { _impl->shutdown_output(); }
    void set_nodelay(bool nodelay) { _impl->set_nodelay(nodelay); }
    bool get_nodelay() const { return _impl->get_nodelay(); }
    void set_keepalive(bool keepalive) { _impl->set_keepalive(keepalive); }
    bool get_keepalive() const { return _impl->get_keepalive(); }
    socket_address local_address() const { return _impl->local_address(); }
};

struct accept_result {
    connected_socket connection;
    socket_address remote_address;
};

class server_socket_impl {
public:
    virtual ~server_socket_impl() = default;
    virtual future<accept_result> accept() = 0;
    virtual void abort_accept() = 0;
    virtual socket_address local_address() const = 0;
};

class server_socket {
    std::unique_ptr<server_socket_impl> _impl;
public:
    server_socket() = default;
    explicit server_socket(std::unique_ptr<server_socket_impl> impl) noexcept : _impl(std::move(impl)) {}
    server_socket(server_socket&&) noexcept = default;
    server_socket& operator=(server_socket&&) noexcept = default;

    explicit operator bool() const noexcept { return bool(_impl); }

    future<accept_result> accept() { return _impl->accept(); }
    // Makes a pending accept() fail with an exception.
    void abort_accept() { _impl->abort_accept(); }
    socket_address local_address() const { return _impl->local_address(); }
};

struct listen_options {
    bool reuse_address = true;
    int listen_backlog = 128;
};

/// Listens on sa. Call it on every shard that should get connections: shard 0
/// owns the listening socket and spreads accepted connections over the
/// shards that listen on the same port.
server_socket listen(socket_address sa, listen_options opts = {});

future<connected_socket> connect(socket_address remote, socket_address local = {});

}
