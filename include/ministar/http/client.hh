/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#pragma once

#include <ministar/core/future.hh>
#include <ministar/http/reply.hh>
#include <ministar/http/request.hh>
#include <ministar/net/socket_address.hh>

namespace ministar::http {

/// A very small HTTP/1.1 client: one connection per request, body read by
/// Content-Length only (no chunked encoding).
class client {
    socket_address _addr;
    size_t _max_content_length = 16 * 1024 * 1024;
public:
    explicit client(socket_address addr) noexcept : _addr(addr) {}
    future<reply> make_request(request req);
};

}
