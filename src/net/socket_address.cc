/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include <ministar/net/socket_address.hh>

#include <charconv>
#include <stdexcept>

#include <arpa/inet.h>

namespace ministar {

socket_address::socket_address(uint32_t ipv4_host_order, uint16_t port) noexcept {
    _sa.sin_family = AF_INET;
    _sa.sin_addr.s_addr = htonl(ipv4_host_order);
    _sa.sin_port = htons(port);
}

uint16_t socket_address::port() const noexcept {
    return ntohs(_sa.sin_port);
}

uint32_t socket_address::ip() const noexcept {
    return ntohl(_sa.sin_addr.s_addr);
}

socket_address socket_address::parse(std::string_view s) {
    auto colon = s.rfind(':');
    if (colon == std::string_view::npos) {
        throw std::invalid_argument("missing port in address: " + std::string(s));
    }
    std::string host(s.substr(0, colon));
    auto port_str = s.substr(colon + 1);
    unsigned port = 0;
    auto [ptr, ec] = std::from_chars(port_str.data(), port_str.data() + port_str.size(), port);
    if (ec != std::errc() || ptr != port_str.data() + port_str.size() || port > 65535) {
        throw std::invalid_argument("bad port in address: " + std::string(s));
    }
    ::in_addr addr;
    if (::inet_pton(AF_INET, host.c_str(), &addr) != 1) {
        throw std::invalid_argument("bad IPv4 address: " + host);
    }
    return socket_address(ntohl(addr.s_addr), port);
}

std::string socket_address::to_string() const {
    char buf[INET_ADDRSTRLEN];
    ::inet_ntop(AF_INET, &_sa.sin_addr, buf, sizeof(buf));
    return std::string(buf) + ":" + std::to_string(port());
}

std::ostream& operator<<(std::ostream& out, const socket_address& sa) {
    return out << sa.to_string();
}

}
