/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include <ministar/core/sleep.hh>
#include <ministar/core/do_with.hh>
#include <ministar/core/reactor.hh>

#include <memory>
#include <optional>

namespace ministar {

future<> sleep(steady_clock_type::duration dur) {
    struct sleeper {
        promise<> done;
        timer tmr;
        explicit sleeper(steady_clock_type::duration dur)
            : tmr([this] { done.set_value(); }) {
            tmr.arm(dur);
        }
    };
    auto s = std::make_unique<sleeper>(dur);
    auto f = s->done.get_future();
    return f.finally([s = std::move(s)] {});
}

future<> sleep_abortable(steady_clock_type::duration dur, abort_source& as) {
    struct sleeper {
        promise<> done;
        timer tmr;
        abort_source::subscription sub;
        sleeper()
            : tmr([this] {
                sub.unsubscribe();
                done.set_value();
            }) {
        }
        void start(steady_clock_type::duration dur, abort_source& as) {
            sub = as.subscribe([this] {
                if (tmr.cancel()) {
                    done.set_exception(sleep_aborted());
                }
            });
            if (!sub) {
                done.set_exception(sleep_aborted());
                return;
            }
            tmr.arm(dur);
        }
    };
    //FIXME: Use do_with() after #12
    auto s = std::make_unique<sleeper>();
    auto fut = s->done.get_future();
    s->start(dur, as);
    return fut.finally([s = std::move(s)] {});
}

}
