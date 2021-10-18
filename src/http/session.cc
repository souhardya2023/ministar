/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#include <ministar/http/session.hh>
#include <ministar/util/random.hh>

namespace ministar::http {

std::string session_store::create(std::string user) {
    auto id = random_token(16);
    _sessions[id] = session{std::move(user), clock::now() + _ttl};
    return id;
}

const session_store::session* session_store::find(const request& req) {
    auto id = cookie(req, "session");
    if (!id) {
        return nullptr;
    }
    auto it = _sessions.find(*id);
    if (it == _sessions.end()) {
        return nullptr;
    }
    if (it->second.expires < clock::now()) {
        _sessions.erase(it);
        return nullptr;
    }
    return &it->second;
}

void session_store::expire() {
    auto now = clock::now();
    for (auto it = _sessions.begin(); it != _sessions.end();) {
        if (it->second.expires < now) {
            it = _sessions.erase(it);
        } else {
            ++it;
        }
    }
}

std::optional<std::string> session_store::cookie(const request& req, std::string_view name) {
    auto header = req.get_header("Cookie");
    std::string_view rest = header;
    while (!rest.empty()) {
        auto semi = rest.find(';');
        auto part = trim(rest.substr(0, semi));
        auto eq = part.find('=');
        if (eq != std::string_view::npos && part.substr(0, eq) == name) {
            return std::string(part.substr(eq + 1));
        }
        if (semi == std::string_view::npos) {
            break;
        }
        rest.remove_prefix(semi + 1);
    }
    return std::nullopt;
}

}
