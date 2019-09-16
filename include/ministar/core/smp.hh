/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include <ministar/core/future.hh>
#include <ministar/core/reactor.hh>
#include <ministar/core/when_all.hh>

namespace ministar {

struct smp_options {
    unsigned smp = 1;
    bool lock_memory = false;
    std::chrono::microseconds task_quota = reactor::default_task_quota;
};

// Understands --smp N, --lock-memory and --task-quota-us N. Unknown
// arguments are left for the application.
smp_options parse_smp_options(int argc, char** argv);

class smp_message_queue {
public:
    struct work_item {
        virtual ~work_item() = default;
        // Runs on the destination shard.
        virtual void process() = 0;
        // Runs back on the shard that submitted the item.
        virtual void complete() = 0;
    };
private:
    std::mutex _lock;
    std::deque<work_item*> _pending;
    std::deque<work_item*> _completed;
    reactor* _from;
    reactor* _to;
public:
    smp_message_queue(reactor* from, reactor* to) : _from(from), _to(to) {}
    void submit_item(work_item* item);
    void respond(work_item* item);
    size_t process_incoming();
    size_t process_completions();
};

class smp {
    static std::vector<std::thread> _threads;
    static std::vector<reactor*> _reactors;
    // _qs[to][from]
    static std::vector<std::vector<std::unique_ptr<smp_message_queue>>> _qs;
public:
    static unsigned count;

    // Starts one reactor thread per shard. Shard 0 is the calling thread.
    static void configure(const smp_options& opts);
    static void join_all();
    static bool poll_queues();

    /// Runs func on the given shard and returns its result on this shard.
    template <typename Func>
    static futurize_t<std::invoke_result_t<Func>> submit_to(unsigned t, Func&& func) noexcept {
        using result = std::invoke_result_t<Func>;
        using value_type = typename futurize_t<result>::value_type;
        if (t == this_shard_id()) {
            return futurize_invoke(std::forward<Func>(func));
        }
        auto* item = new async_work_item<std::decay_t<Func>, value_type>(*_qs[t][this_shard_id()], std::forward<Func>(func));
        auto fut = item->get_future();
        _qs[t][this_shard_id()]->submit_item(item);
        return fut;
    }

    /// Runs func on every shard, this one included.
    template <typename Func>
    static future<> invoke_on_all(Func func) noexcept {
        std::vector<future<>> futures;
        futures.reserve(count);
        for (unsigned i = 0; i < count; ++i) {
            futures.push_back(submit_to(i, func).discard_result());
        }
        return when_all_succeed(std::move(futures));
    }

    static std::vector<unsigned> all_cpus() {
        std::vector<unsigned> ret(count);
        for (unsigned i = 0; i < count; ++i) {
            ret[i] = i;
        }
        return ret;
    }

private:
    template <typename Func, typename T>
    class async_work_item final : public smp_message_queue::work_item {
        smp_message_queue& _queue;
        Func _func;
        promise<T> _promise;
        std::optional<internal::value_t<T>> _result;
        std::exception_ptr _ex;
    public:
        template <typename F>
        async_work_item(smp_message_queue& q, F&& func) : _queue(q), _func(std::forward<F>(func)) {}
        future<T> get_future() { return _promise.get_future(); }
        void process() override {
            futurize_invoke(_func).then_wrapped([this] (future<T> f) {
                if (f.failed()) {
                    _ex = f.get_exception();
                } else {
                    _result.emplace(f.get());
                }
                _queue.respond(this);
            }).ignore_ready_future();
        }
        void complete() override {
            if (_ex) {
                _promise.set_exception(std::move(_ex));
            } else if constexpr (std::is_void_v<T>) {
                _promise.set_value();
            } else {
                _promise.set_value(std::move(*_result));
            }
            delete this;
        }
    };

    static void start_shard(unsigned id, const smp_options& opts);
    static void apply_options(const smp_options& opts);
    static std::chrono::microseconds _task_quota;
};

}
