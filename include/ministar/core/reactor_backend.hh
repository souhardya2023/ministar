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
    // Makes a blocked wait_and_process() return. Safe to call from any thread.
    virtual void signal_wakeup() noexcept = 0;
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
    int _wakeup_fd = -1;
    std::unordered_map<int, fd_state> _fds;
public:
    reactor_backend_epoll();
    ~reactor_backend_epoll() override;
    bool wait_and_process(int timeout_ms) override;
    future<> readable(int fd) override;
    future<> writable(int fd) override;
    void forget(int fd) noexcept override;
    void signal_wakeup() noexcept override;
private:
    future<> get_epoll_future(int fd, int event);
    void update_interest(int fd, fd_state& st);
};


std::unique_ptr<reactor_backend> make_default_backend();

}
