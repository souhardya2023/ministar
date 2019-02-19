/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include <ministar/core/app-template.hh>
#include <ministar/core/reactor.hh>
#include <ministar/util/log.hh>

namespace ministar {

static logger app_logger("app");

int run_app(const smp_options& opts, std::function<future<int> ()> func) {
    smp::configure(opts);
    int exit_code = 0;
    schedule(make_task([&exit_code, func = std::move(func)] () mutable {
        futurize_invoke(func).then_wrapped([&exit_code] (future<int> f) {
            if (f.failed()) {
                app_logger.error("application failed: {}", f.get_exception());
                exit_code = 1;
            } else {
                exit_code = f.get();
            }
            return smp::invoke_on_all([] {
                if (this_shard_id() != 0) {
                    engine().stop();
                }
            });
        }).then_wrapped([] (future<> f) {
            if (f.failed()) {
                app_logger.error("failed to stop shards: {}", f.get_exception());
            }
            engine().stop();
        }).ignore_ready_future();
    }));
    engine().run();
    smp::join_all();
    return exit_code;
}

}
