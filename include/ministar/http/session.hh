/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <unordered_map>

#include <ministar/http/request.hh>

namespace ministar::http {

/// Per-shard in-memory sessions keyed by a random id sent in a cookie.
class session_store {
public:
    using clock = std::chrono::steady_clock;
    struct session {
        std::string user;
        clock::time_point expires;
    };
private:
    std::unordered_map<std::string, session> _sessions;
    clock::duration _ttl;
public:
    explicit session_store(clock::duration ttl = std::chrono::minutes(30)) : _ttl(ttl) {}

    /// Creates a session and returns its id.
    std::string create(std::string user);
    /// Returns the session named by the request's "session" cookie, if it is
    /// still valid.
    const session* find(const request& req);
    void expire();
    size_t size() const noexcept { return _sessions.size(); }

    static std::optional<std::string> cookie(const request& req, std::string_view name);
};

}
