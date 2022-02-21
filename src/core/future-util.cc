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
    return do_with(promise<>(), std::make_unique<timer>(), abort_source::subscription(),
            [dur, &as] (promise<>& done, std::unique_ptr<timer>& tmr, abort_source::subscription& sub) {
        auto f = done.get_future();
        sub = as.subscribe([&done, &tmr] {
            if (tmr->cancel()) {
                done.set_exception(sleep_aborted());
            }
        });
        if (!sub) {
            done.set_exception(sleep_aborted());
            return f;
        }
        tmr->set_callback([&done, &sub] {
            sub.unsubscribe();
            done.set_value();
        });
        tmr->arm(dur);
        return f;
    });
}

}
