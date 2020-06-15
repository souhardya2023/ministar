/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <memory>
#include <unordered_map>

#include <ministar/core/future.hh>

namespace ministar {

// The part of the reactor that waits for file descriptors. Only epoll exists
// today, the interface is kept virtual so a poll() or io_uring backend can be
// dropped in later.
class reactor_backend {
public:
    virtual ~reactor_backend() = default;
    // Waits for at most timeout_ms (0 = do not block) and resolves the futures
    // of descriptors that became ready. Returns true if anything happened.
    virtual bool wait_and_process(int timeout_ms) = 0;
    virtual future<> readable(int fd) = 0;
    virtual future<> writable(int fd) = 0;
    virtual void forget(int fd) noexcept = 0;
};

class reactor_backend_epoll final : public reactor_backend {
    struct fd_state {
        int events_requested = 0;
        promise<> readable;
        promise<> writable;
        bool has_reader = false;
        bool has_writer = false;
    };
    int _epollfd = -1;
    std::unordered_map<int, fd_state> _fds;
public:
    reactor_backend_epoll();
    ~reactor_backend_epoll() override;
    bool wait_and_process(int timeout_ms) override;
    future<> readable(int fd) override;
    future<> writable(int fd) override;
    void forget(int fd) noexcept override;
private:
    future<> get_epoll_future(int fd, int event);
    void update_interest(int fd, fd_state& st);
};

// Lets other shards wake this one up when it sleeps with nothing to do.
// FIXME: unify with reactor_backend_epoll, this is a second epoll context per shard
class wakeup_context {
    int _epollfd = -1;
    int _eventfd = -1;
public:
    wakeup_context();
    ~wakeup_context();
    void signal() noexcept;
    // Blocks for at most timeout_ms. Returns true if it was signalled.
    bool wait(int timeout_ms) noexcept;
};

std::unique_ptr<reactor_backend> make_default_backend();

}
