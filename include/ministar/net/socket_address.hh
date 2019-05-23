/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>

#include <netinet/in.h>

namespace ministar {

/// An IPv4 address and port. IPv6 is not supported.
class socket_address {
    ::sockaddr_in _sa{};
public:
    socket_address() noexcept {
        _sa.sin_family = AF_INET;
    }
    explicit socket_address(const ::sockaddr_in& sa) noexcept : _sa(sa) {}
    socket_address(uint32_t ipv4_host_order, uint16_t port) noexcept;

    /// Parses "a.b.c.d:port". Throws std::invalid_argument on bad input.
    static socket_address parse(std::string_view s);

    uint16_t port() const noexcept;
    uint32_t ip() const noexcept;
    bool is_unspecified() const noexcept { return ip() == 0 && port() == 0; }

    const ::sockaddr* as_posix_sockaddr() const noexcept {
        return reinterpret_cast<const ::sockaddr*>(&_sa);
    }
    ::sockaddr* as_posix_sockaddr() noexcept {
        return reinterpret_cast<::sockaddr*>(&_sa);
    }
    static constexpr ::socklen_t length() noexcept { return sizeof(::sockaddr_in); }

    std::string to_string() const;

    bool operator==(const socket_address& o) const noexcept {
        return ip() == o.ip() && port() == o.port();
    }
    bool operator!=(const socket_address& o) const noexcept { return !(*this == o); }
};

std::ostream& operator<<(std::ostream& out, const socket_address& sa);

inline socket_address ipv4_loopback(uint16_t port) {
    return socket_address(0x7f000001, port);
}

}
