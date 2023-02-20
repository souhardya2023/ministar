/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#include <ministar/util/random.hh>
#include <ministar/core/reactor.hh>

#include <chrono>
#include <random>
#include <system_error>

#include <sys/random.h>

namespace ministar {

namespace {

std::string to_hex(const std::string& raw) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(raw.size() * 2);
    for (unsigned char c : raw) {
        out += digits[c >> 4];
        out += digits[c & 15];
    }
    return out;
}

}

std::string random_token(size_t nbytes) {
    if (nbytes == 0) {
        return {};
    }
    std::string raw(nbytes, '\0');
    auto r = ::getrandom(raw.data(), nbytes, GRND_NONBLOCK);
    if (r != ssize_t(nbytes)) {
        // TODO: better source of randomness than the clock when getrandom()
        // would block (early boot)? Good enough for session ids for now.
        static thread_local std::mt19937_64 gen(
                std::chrono::steady_clock::now().time_since_epoch().count() ^ this_shard_id());
        for (auto& c : raw) {
            c = char(gen());
        }
    }
    return to_hex(raw);
}

}
