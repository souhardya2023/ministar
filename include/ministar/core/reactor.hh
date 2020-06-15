/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <vector>

#include <ministar/core/future.hh>
#include <ministar/core/reactor_backend.hh>
#include <ministar/core/task.hh>
#include <ministar/core/timer.hh>

namespace ministar {

// Something the reactor calls on every loop iteration, e.g. to drain the
// cross-shard queues. poll() returns true if it did any work.
class pollfn {
public:
    virtual ~pollfn() = default;
    virtual bool poll() = 0;
};

class reactor {
public:
    using clock = steady_clock_type;
    static constexpr auto default_task_quota = std::chrono::microseconds(500);
private:
    unsigned _id;
    std::unique_ptr<reactor_backend> _backend;
    wakeup_context _wakeup;
    std::deque<task*> _task_queue;
    std::vector<std::unique_ptr<pollfn>> _pollers;
    std::multimap<timer::time_point, timer*> _timers;
    std::atomic<bool> _sleeping{false};
    bool _stopping = false;
    int _return = 0;
    clock::duration _task_quota = default_task_quota;
    uint64_t _tasks_processed = 0;
    uint64_t _polls = 0;
public:
    explicit reactor(unsigned id);
    ~reactor();
    reactor(const reactor&) = delete;
    reactor& operator=(const reactor&) = delete;

    unsigned id() const noexcept { return _id; }

    void add_task(task* t) noexcept { _task_queue.push_back(t); }
    void add_urgent_task(task* t) noexcept { _task_queue.push_front(t); }

    // Runs the event loop on the calling thread until stop() is called.
    int run();
    void stop(int code = 0) noexcept;
    bool stopping() const noexcept { return _stopping; }

    // Thread safe: makes a sleeping reactor look at its queues again.
    void wakeup() noexcept;

    void register_poller(std::unique_ptr<pollfn> p) { _pollers.push_back(std::move(p)); }

    future<> readable(int fd) { return _backend->readable(fd); }
    future<> writable(int fd) { return _backend->writable(fd); }
    void forget(int fd) noexcept { _backend->forget(fd); }

    void set_task_quota(clock::duration quota) noexcept { _task_quota = quota; }
    uint64_t tasks_processed() const noexcept { return _tasks_processed; }
    size_t pending_tasks() const noexcept { return _task_queue.size(); }

private:
    void add_timer(timer* t);
    void del_timer(timer* t) noexcept;
    bool run_some_tasks();
    bool poll_once();
    bool expire_timers();
    int sleep_timeout_ms() const;
    void sleep(int timeout_ms);

    friend class timer;
};

reactor& engine();
bool engine_is_ready() noexcept;
unsigned this_shard_id() noexcept;

namespace internal {
// Creates the reactor of the calling thread. Used by smp and by tests.
void allocate_reactor(unsigned id);
void free_reactor() noexcept;
}

}
