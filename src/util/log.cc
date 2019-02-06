/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include <ministar/util/log.hh>
#include <ministar/core/reactor.hh>

#include <cstdio>
#include <mutex>
#include <vector>

namespace ministar {

namespace {

struct logger_registry {
    std::mutex lock;
    std::vector<logger*> loggers;
    log_level level = log_level::info;
};

logger_registry& registry() {
    static logger_registry r;
    return r;
}

const char* level_name(log_level l) {
    switch (l) {
    case log_level::error: return "ERROR";
    case log_level::warn: return "WARN ";
    case log_level::info: return "INFO ";
    case log_level::debug: return "DEBUG";
    case log_level::trace: return "TRACE";
    }
    return "?????";
}

}

std::ostream& operator<<(std::ostream& out, const std::exception_ptr& ex) {
    if (!ex) {
        return out << "null";
    }
    try {
        std::rethrow_exception(ex);
    } catch (const std::exception& e) {
        out << e.what();
    } catch (...) {
        out << "unknown exception";
    }
    return out;
}

logger::logger(std::string name) : _name(std::move(name)) {
    auto& r = registry();
    std::lock_guard<std::mutex> g(r.lock);
    _level.store(r.level, std::memory_order_relaxed);
    r.loggers.push_back(this);
}

void logger::write(log_level l, const std::string& msg) {
    // One fprintf per line so lines from different shards do not interleave.
    std::fprintf(stderr, "%s [shard %u] %s - %s\n", level_name(l), this_shard_id(), _name.c_str(), msg.c_str());
}

void set_global_log_level(log_level l) {
    auto& r = registry();
    std::lock_guard<std::mutex> g(r.lock);
    r.level = l;
    for (auto* lg : r.loggers) {
        lg->set_level(l);
    }
}

}
