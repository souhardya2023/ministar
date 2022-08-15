/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include <ministar/net/posix-stack.hh>
#include <ministar/core/reactor.hh>
#include <ministar/core/smp.hh>
#include <ministar/util/log.hh>

#include <array>
#include <cerrno>
#include <system_error>
#include <unordered_map>

#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

namespace ministar::net {

static logger net_logger("posix-stack");

namespace {

constexpr unsigned max_shards = 256;
std::array<std::atomic<uint32_t>, max_shards> connections_per_shard{};

thread_local std::unordered_map<uint16_t, posix_ap_server_socket_impl*> ap_sockets;

[[noreturn]] void throw_errno(const char* what) {
    throw std::system_error(errno, std::system_category(), what);
}

int make_socket() {
    int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd == -1) {
        throw_errno("socket");
    }
    return fd;
}

}

uint32_t live_connections(unsigned shard) noexcept {
    return connections_per_shard[shard].load(std::memory_order_relaxed);
}

pollable_fd& pollable_fd::operator=(pollable_fd&& x) noexcept {
    if (this != &x) {
        this->~pollable_fd();
        _fd = std::exchange(x._fd, -1);
    }
    return *this;
}

pollable_fd::~pollable_fd() {
    if (_fd != -1) {
        engine().forget(_fd);
        ::close(_fd);
    }
}

int pollable_fd::release() noexcept {
    if (_fd != -1) {
        engine().forget(_fd);
    }
    return std::exchange(_fd, -1);
}

future<temporary_buffer<char>> pollable_fd::read_some(size_t max) {
    temporary_buffer<char> buf(max);
    auto r = ::read(_fd, buf.get_write(), max);
    if (r >= 0) {
        buf.trim(r);
        return make_ready_future<temporary_buffer<char>>(std::move(buf));
    }
    if (errno != EAGAIN && errno != EWOULDBLOCK) {
        return make_exception_future<temporary_buffer<char>>(std::system_error(errno, std::system_category(), "read"));
    }
    return engine().readable(_fd).then([this, max] {
        return read_some(max);
    });
}

future<> pollable_fd::write_all(const char* data, size_t len) {
    while (len) {
        auto r = ::send(_fd, data, len, MSG_NOSIGNAL);
        if (r > 0) {
            data += r;
            len -= r;
            continue;
        }
        if (r == -1 && errno != EAGAIN && errno != EWOULDBLOCK) {
            return make_exception_future<>(std::system_error(errno, std::system_category(), "send"));
        }
        return engine().writable(_fd).then([this, data, len] {
            return write_all(data, len);
        });
    }
    return make_ready_future<>();
}

future<std::tuple<pollable_fd, socket_address>> pollable_fd::accept() {
    socket_address sa;
    ::socklen_t len = socket_address::length();
    int fd = ::accept4(_fd, sa.as_posix_sockaddr(), &len, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (fd != -1) {
        return make_ready_future<std::tuple<pollable_fd, socket_address>>(pollable_fd(fd), sa);
    }
    if (errno != EAGAIN && errno != EWOULDBLOCK) {
        return make_exception_future<std::tuple<pollable_fd, socket_address>>(std::system_error(errno, std::system_category(), "accept4"));
    }
    return engine().readable(_fd).then([this] {
        return accept();
    });
}

future<> pollable_fd::connect(const socket_address& sa) {
    int r = ::connect(_fd, sa.as_posix_sockaddr(), socket_address::length());
    if (r == 0) {
        return make_ready_future<>();
    }
    if (errno != EINPROGRESS) {
        return make_exception_future<>(std::system_error(errno, std::system_category(), "connect"));
    }
    return engine().writable(_fd).then([this] {
        int err = 0;
        ::socklen_t len = sizeof(err);
        ::getsockopt(_fd, SOL_SOCKET, SO_ERROR, &err, &len);
        if (err) {
            throw std::system_error(err, std::system_category(), "connect");
        }
    });
}

void pollable_fd::shutdown(int how) noexcept {
    ::shutdown(_fd, how);
}

namespace {

class posix_data_source final : public data_source_impl {
    std::shared_ptr<pollable_fd> _fd;
public:
    explicit posix_data_source(std::shared_ptr<pollable_fd> fd) noexcept : _fd(std::move(fd)) {}
    future<temporary_buffer<char>> get() override {
        return _fd->read_some(8192);
    }
};

class posix_data_sink final : public data_sink_impl {
    std::shared_ptr<pollable_fd> _fd;
public:
    explicit posix_data_sink(std::shared_ptr<pollable_fd> fd) noexcept : _fd(std::move(fd)) {}
    future<> put(temporary_buffer<char> buf) override {
        auto* p = buf.get();
        auto n = buf.size();
        return _fd->write_all(p, n).finally([buf = std::move(buf)] {});
    }
    future<> close() override {
        _fd->shutdown(SHUT_WR);
        return make_ready_future<>();
    }
};

class posix_connected_socket_impl final : public connected_socket_impl {
    std::shared_ptr<pollable_fd> _fd;
    unsigned _shard;
public:
    explicit posix_connected_socket_impl(pollable_fd fd)
        : _fd(std::make_shared<pollable_fd>(std::move(fd)))
        , _shard(this_shard_id()) {
        connections_per_shard[_shard].fetch_add(1, std::memory_order_relaxed);
    }
    ~posix_connected_socket_impl() override {
        connections_per_shard[_shard].fetch_sub(1, std::memory_order_relaxed);
    }
    std::unique_ptr<data_source_impl> source() override {
        return std::make_unique<posix_data_source>(_fd);
    }
    std::unique_ptr<data_sink_impl> sink() override {
        return std::make_unique<posix_data_sink>(_fd);
    }
    void shutdown_input() override {
        _fd->shutdown(SHUT_RD);
    }
    void shutdown_output() override {
        _fd->shutdown(SHUT_WR);
    }
    void set_nodelay(bool nodelay) override {
        set_int_option(IPPROTO_TCP, TCP_NODELAY, nodelay);
    }
    bool get_nodelay() const override {
        return get_int_option(IPPROTO_TCP, TCP_NODELAY);
    }
    void set_keepalive(bool keepalive) override {
        set_int_option(SOL_SOCKET, SO_KEEPALIVE, keepalive);
    }
    bool get_keepalive() const override {
        return get_int_option(SOL_SOCKET, SO_KEEPALIVE);
    }
    socket_address local_address() const override {
        socket_address sa;
        ::socklen_t len = socket_address::length();
        ::getsockname(_fd->get(), sa.as_posix_sockaddr(), &len);
        return sa;
    }
private:
    void set_int_option(int level, int name, int value) {
        if (::setsockopt(_fd->get(), level, name, &value, sizeof(value)) == -1) {
            throw_errno("setsockopt");
        }
    }
    int get_int_option(int level, int name) const {
        int value = 0;
        ::socklen_t len = sizeof(value);
        if (::getsockopt(_fd->get(), level, name, &value, &len) == -1) {
            throw_errno("getsockopt");
        }
        return value;
    }
};

}

std::unique_ptr<connected_socket_impl> make_posix_connected_socket(pollable_fd fd) {
    return std::make_unique<posix_connected_socket_impl>(std::move(fd));
}

unsigned posix_server_socket_impl::pick_shard() noexcept {
    // FIXME: round-robin for now, a long-lived connection can leave one shard
    // with most of the load. Pick the least loaded shard instead.
    auto cpu = _next_shard;
    _next_shard = (_next_shard + 1) % smp::count;
    return cpu;
}

future<accept_result> posix_server_socket_impl::accept() {
    if (_aborted) {
        return make_exception_future<accept_result>(std::system_error(ECONNABORTED, std::system_category(), "accept aborted"));
    }
    return _lfd.accept().then([this] (std::tuple<pollable_fd, socket_address> r) -> future<accept_result> {
        auto fd = std::move(std::get<0>(r));
        auto sa = std::get<1>(r);
        auto cpu = pick_shard();
        ++_accepted;
        if (cpu != this_shard_id()) {
            ++_moved;
        }
        if (_moved && _moved % 100000 == 0) {
            net_logger.debug("{} connections moved to other shards so far", _moved);
        }
        net_logger.trace("accepted {} for shard {} ({} so far, {} moved)", sa, cpu, _accepted, _moved);
        if (cpu == this_shard_id()) {
            return make_ready_future<accept_result>(accept_result{connected_socket(make_posix_connected_socket(std::move(fd))), sa});
        }
        // FIXME: future is discarded
        (void)smp::submit_to(cpu, [port = _sa.port(), fd = fd.release(), sa] {
            posix_ap_server_socket_impl::move_connected_socket(port, fd, sa);
        });
        return accept();
    });
}

void posix_server_socket_impl::abort_accept() {
    _aborted = true;
    _lfd.shutdown(SHUT_RD);
}

posix_ap_server_socket_impl::posix_ap_server_socket_impl(socket_address sa)
    : _port(sa.port()), _sa(sa) {
    ap_sockets[_port] = this;
}

posix_ap_server_socket_impl::~posix_ap_server_socket_impl() {
    auto it = ap_sockets.find(_port);
    if (it != ap_sockets.end() && it->second == this) {
        ap_sockets.erase(it);
    }
}

future<accept_result> posix_ap_server_socket_impl::accept() {
    if (!_conns.empty()) {
        auto c = std::move(_conns.front());
        _conns.pop_front();
        return make_ready_future<accept_result>(std::move(c));
    }
    _waiter.emplace();
    return _waiter->get_future();
}

void posix_ap_server_socket_impl::abort_accept() {
    if (_waiter) {
        auto w = std::move(*_waiter);
        _waiter.reset();
        w.set_exception(std::system_error(ECONNABORTED, std::system_category(), "accept aborted"));
    }
}

void posix_ap_server_socket_impl::move_connected_socket(uint16_t port, int fd, socket_address remote) {
    auto it = ap_sockets.find(port);
    if (it == ap_sockets.end()) {
        net_logger.warn("no listener for port {} on shard {}, dropping connection from {}", port, this_shard_id(), remote);
        ::close(fd);
        return;
    }
    auto* s = it->second;
    accept_result ar{connected_socket(make_posix_connected_socket(pollable_fd(fd))), remote};
    if (s->_waiter) {
        auto w = std::move(*s->_waiter);
        s->_waiter.reset();
        w.set_value(std::move(ar));
    } else {
        s->_conns.push_back(std::move(ar));
    }
}

}

namespace ministar {

server_socket listen(socket_address sa, listen_options opts) {
    if (this_shard_id() != 0) {
        return server_socket(std::make_unique<net::posix_ap_server_socket_impl>(sa));
    }
    net::pollable_fd fd(net::make_socket());
    if (opts.reuse_address) {
        int one = 1;
        ::setsockopt(fd.get(), SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    }
    if (::bind(fd.get(), sa.as_posix_sockaddr(), socket_address::length()) == -1) {
        net::throw_errno("bind");
    }
    if (::listen(fd.get(), opts.listen_backlog) == -1) {
        net::throw_errno("listen");
    }
    // Port 0 means any port: read back the one the kernel picked.
    ::socklen_t len = socket_address::length();
    ::getsockname(fd.get(), sa.as_posix_sockaddr(), &len);
    return server_socket(std::make_unique<net::posix_server_socket_impl>(std::move(fd), sa));
}

future<connected_socket> connect(socket_address remote, socket_address local) {
    auto fd = std::make_unique<net::pollable_fd>(net::make_socket());
    if (!local.is_unspecified()) {
        if (::bind(fd->get(), local.as_posix_sockaddr(), socket_address::length()) == -1) {
            return make_exception_future<connected_socket>(std::system_error(errno, std::system_category(), "bind"));
        }
    }
    auto& ref = *fd;
    return ref.connect(remote).then([fd = std::move(fd)] () mutable {
        return connected_socket(net::make_posix_connected_socket(std::move(*fd)));
    });
}

}
