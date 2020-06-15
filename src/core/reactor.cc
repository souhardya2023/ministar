/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include <ministar/core/reactor.hh>
#include <ministar/util/log.hh>

#include <algorithm>
#include <cassert>

namespace ministar {

static logger reactor_logger("reactor");

static thread_local reactor* local_engine = nullptr;
static thread_local unsigned local_shard_id = 0;

reactor& engine() {
    assert(local_engine && "no reactor on this thread");
    return *local_engine;
}

bool engine_is_ready() noexcept {
    return local_engine != nullptr;
}

unsigned this_shard_id() noexcept {
    return local_shard_id;
}

void schedule(task* t) noexcept {
    engine().add_task(t);
}

namespace internal {

void allocate_reactor(unsigned id) {
    assert(!local_engine);
    local_shard_id = id;
    local_engine = new reactor(id);
}

void free_reactor() noexcept {
    delete local_engine;
    local_engine = nullptr;
}

}

timer::~timer() {
    cancel();
}

void timer::arm(time_point until, std::optional<duration> period) {
    assert(!_armed);
    _expiry = until;
    _period = period;
    _armed = true;
    engine().add_timer(this);
}

bool timer::cancel() noexcept {
    if (!_armed) {
        return false;
    }
    _armed = false;
    engine().del_timer(this);
    return true;
}

reactor::reactor(unsigned id)
    : _id(id)
    , _backend(make_default_backend()) {
}

reactor::~reactor() {
    // Tasks left behind belong to futures nobody will look at anymore.
    for (auto* t : _task_queue) {
        delete t;
    }
}

void reactor::add_timer(timer* t) {
    t->_link = _timers.emplace(t->_expiry, t);
}

void reactor::del_timer(timer* t) noexcept {
    _timers.erase(t->_link);
}

bool reactor::expire_timers() {
    auto now = clock::now();
    bool fired = false;
    while (!_timers.empty() && _timers.begin()->first <= now) {
        auto* t = _timers.begin()->second;
        _timers.erase(_timers.begin());
        t->_armed = false;
        if (t->_period) {
            t->_expiry = now + *t->_period;
            t->_armed = true;
            add_timer(t);
        }
        fired = true;
        try {
            t->_callback();
        } catch (...) {
            reactor_logger.error("timer callback failed: {}", std::current_exception());
        }
    }
    return fired;
}

bool reactor::run_some_tasks() {
    if (_task_queue.empty()) {
        return false;
    }
    auto start = clock::now();
    unsigned n = 0;
    while (!_task_queue.empty()) {
        auto* t = _task_queue.front();
        _task_queue.pop_front();
        t->run_and_dispose();
        ++_tasks_processed;
        // Checking the clock on every task is too slow, look every 16 tasks.
        if ((++n & 15) == 0 && clock::now() - start > _task_quota) {
            break;
        }
    }
    return true;
}

bool reactor::poll_once() {
    bool work = false;
    ++_polls;
    for (auto& p : _pollers) {
        work |= p->poll();
    }
    work |= _backend->wait_and_process(0);
    work |= expire_timers();
    return work;
}

int reactor::sleep_timeout_ms() const {
    if (_timers.empty()) {
        return 1000;
    }
    auto delta = _timers.begin()->first - clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(delta).count();
    // A timer that already expired gives a negative delta, and epoll_wait()
    // takes a negative timeout as "forever".
    return std::clamp<long>(ms + 1, 0, 1000);
}

void reactor::sleep(int timeout_ms) {
    _sleeping.store(true, std::memory_order_seq_cst);
    // Look at the queues once more, a shard may have posted work before
    // seeing _sleeping.
    bool work = false;
    for (auto& p : _pollers) {
        work |= p->poll();
    }
    if (!work) {
        // Sockets are only noticed when the wakeup context returns, so keep
        // the sleep short for now.
        if (!_backend->wait_and_process(0)) {
            _wakeup.wait(std::min(timeout_ms, 10));
        }
    }
    _sleeping.store(false, std::memory_order_relaxed);
}

void reactor::wakeup() noexcept {
    if (_sleeping.load(std::memory_order_seq_cst)) {
        _wakeup.signal();
    }
}

int reactor::run() {
    reactor_logger.debug("shard {} starting", _id);
    while (!_stopping) {
        bool work = run_some_tasks();
        work |= poll_once();
        if (!work && _task_queue.empty() && !_stopping) {
            sleep(sleep_timeout_ms());
        }
    }
    // Let continuations of the stop request finish.
    while (run_some_tasks()) {
    }
    reactor_logger.debug("shard {} stopped after {} tasks", _id, _tasks_processed);
    return _return;
}

void reactor::stop(int code) noexcept {
    _return = code;
    _stopping = true;
    wakeup();
}

}
