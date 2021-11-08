/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <atomic>
#include <deque>
#include <optional>
#include <tuple>

#include <ministar/core/future.hh>
#include <ministar/core/temporary_buffer.hh>
#include <ministar/net/api.hh>

namespace ministar::net {

/// A non-blocking file descriptor registered with the reactor.
class pollable_fd {
    int _fd = -1;
public:
    pollable_fd() = default;
    explicit pollable_fd(int fd) noexcept : _fd(fd) {}
    pollable_fd(pollable_fd&& x) noexcept : _fd(std::exchange(x._fd, -1)) {}
    pollable_fd& operator=(pollable_fd&& x) noexcept;
    ~pollable_fd();

    int get() const noexcept { return _fd; }
    int release() noexcept;

    future<temporary_buffer<char>> read_some(size_t max);
    future<> write_all(const char* data, size_t len);
    future<std::tuple<pollable_fd, socket_address>> accept();
    future<> connect(const socket_address& sa);
    void shutdown(int how) noexcept;
};

class posix_server_socket_impl final : public server_socket_impl {
    pollable_fd _lfd;
    socket_address _sa;
    std::optional<promise<>> _abort;
    bool _aborted = false;
    unsigned _next_shard = 0;
    uint64_t _accepted = 0;
    uint64_t _moved = 0;
public:
    posix_server_socket_impl(pollable_fd lfd, socket_address sa) noexcept : _lfd(std::move(lfd)), _sa(sa) {}
    future<accept_result> accept() override;
    void abort_accept() override;
    socket_address local_address() const override { return _sa; }
private:
    unsigned pick_shard() noexcept;
};

/// Stands in for the listening socket on shards other than 0: shard 0 hands
/// it the connections it accepted.
class posix_ap_server_socket_impl final : public server_socket_impl {
    uint16_t _port;
    socket_address _sa;
    std::deque<accept_result> _conns;
    std::optional<promise<accept_result>> _waiter;
public:
    explicit posix_ap_server_socket_impl(socket_address sa);
    ~posix_ap_server_socket_impl() override;
    future<accept_result> accept() override;
    void abort_accept() override;
    socket_address local_address() const override { return _sa; }

    static void move_connected_socket(uint16_t port, int fd, socket_address remote);
};

std::unique_ptr<connected_socket_impl> make_posix_connected_socket(pollable_fd fd);

// Connections currently open on each shard.
uint32_t live_connections(unsigned shard) noexcept;

}
