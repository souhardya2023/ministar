/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include <ministar/core/smp.hh>
#include <ministar/core/memory.hh>
#include <ministar/util/log.hh>

#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <string>
#include <system_error>

#include <sys/mman.h>

namespace ministar {

static logger smp_logger("smp");

unsigned smp::count = 1;
std::vector<std::thread> smp::_threads;
std::vector<reactor*> smp::_reactors;
std::vector<std::vector<std::unique_ptr<smp_message_queue>>> smp::_qs;
std::chrono::microseconds smp::_task_quota = reactor::default_task_quota;

void smp_message_queue::submit_item(work_item* item) {
    {
        std::lock_guard<std::mutex> g(_lock);
        _pending.push_back(item);
    }
    _to->wakeup();
}

void smp_message_queue::respond(work_item* item) {
    {
        std::lock_guard<std::mutex> g(_lock);
        _completed.push_back(item);
    }
    _from->wakeup();
}

size_t smp_message_queue::process_incoming() {
    std::deque<work_item*> items;
    {
        std::lock_guard<std::mutex> g(_lock);
        items.swap(_pending);
    }
    for (auto* item : items) {
        item->process();
    }
    return items.size();
}

size_t smp_message_queue::process_completions() {
    std::deque<work_item*> items;
    {
        std::lock_guard<std::mutex> g(_lock);
        items.swap(_completed);
    }
    for (auto* item : items) {
        item->complete();
    }
    return items.size();
}

bool smp::poll_queues() {
    size_t got = 0;
    auto me = this_shard_id();
    for (unsigned i = 0; i < count; ++i) {
        if (i == me) {
            continue;
        }
        got += _qs[me][i]->process_incoming();
        got += _qs[i][me]->process_completions();
    }
    return got != 0;
}

namespace {

class smp_pollfn final : public pollfn {
public:
    bool poll() override {
        return smp::poll_queues();
    }
};

}

smp_options parse_smp_options(int argc, char** argv) {
    smp_options opts;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--smp" && i + 1 < argc) {
            opts.smp = std::max(1, std::atoi(argv[++i]));
        } else if (arg == "--lock-memory") {
            opts.lock_memory = true;
        } else if (arg == "--task-quota-us" && i + 1 < argc) {
            opts.task_quota = std::chrono::microseconds(std::atoi(argv[++i]));
        }
    }
    return opts;
}

void smp::apply_options(const smp_options& opts) {
    // FIXME: apply_options() is called from smp::configure() before the
    // reactors exist, so the shard id below is always 0 and the quota goes
    // through a global for now
    smp_logger.debug("shard {}: task quota {}us", this_shard_id(), opts.task_quota.count());
    _task_quota = opts.task_quota;
}

void smp::start_shard(unsigned id, const smp_options& opts) {
    internal::allocate_reactor(id);
    engine().register_poller(std::make_unique<smp_pollfn>());
    engine().set_task_quota(_task_quota);
}

void smp::configure(const smp_options& opts) {
    count = opts.smp;
    apply_options(opts);
    if (opts.lock_memory) {
        if (::mlockall(MCL_CURRENT | MCL_FUTURE) != 0) {
            // FIXME: should this be fatal? For now just warn and keep going,
            // it fails without CAP_IPC_LOCK on most dev machines
            smp_logger.warn("mlockall failed: {}, continuing without locked memory", std::strerror(errno));
        }
    }
    _reactors.assign(count, nullptr);

    // Shard threads may still be waking up after configure() returns, so
    // the start-up state must not live on this stack.
    struct startup {
        std::mutex lock;
        std::condition_variable cv;
        unsigned ready = 0;
    };
    auto st = std::make_shared<startup>();

    start_shard(0, opts);
    _reactors[0] = &engine();
    for (unsigned i = 1; i < count; ++i) {
        _threads.emplace_back([i, opts, st] {
            start_shard(i, opts);
            {
                std::lock_guard<std::mutex> g(st->lock);
                _reactors[i] = &engine();
                ++st->ready;
            }
            st->cv.notify_all();
            // Do not run before every shard has its queues.
            {
                std::unique_lock<std::mutex> g(st->lock);
                st->cv.wait(g, [&] { return st->ready == count; });
            }
            engine().run();
            internal::free_reactor();
        });
    }
    {
        std::unique_lock<std::mutex> g(st->lock);
        st->cv.wait(g, [&] { return st->ready == count - 1; });
        _qs.resize(count);
        for (unsigned to = 0; to < count; ++to) {
            _qs[to].resize(count);
            for (unsigned from = 0; from < count; ++from) {
                if (to != from) {
                    _qs[to][from] = std::make_unique<smp_message_queue>(_reactors[from], _reactors[to]);
                }
            }
        }
        ++st->ready;
    }
    st->cv.notify_all();
    for (unsigned i = 1; i < count; ++i) {
        // FIXME: handle exceptions
        (void)submit_to(i, [] {
            memory::init_local_pool();
        });
    }
    smp_logger.debug("started {} shards", count);
}

void smp::join_all() {
    for (auto& t : _threads) {
        t.join();
    }
    _threads.clear();
    _qs.clear();
    _reactors.clear();
    internal::free_reactor();
    count = 1;
}

}
