/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <utility>

namespace ministar {

class task {
public:
    virtual ~task() noexcept = default;
    virtual void run_and_dispose() noexcept = 0;
};

namespace internal {

template <typename Func>
class lambda_task final : public task {
    Func _func;
public:
    explicit lambda_task(Func&& func) : _func(std::move(func)) {}
    void run_and_dispose() noexcept override {
        _func();
        delete this;
    }
};

}

template <typename Func>
task* make_task(Func&& func) {
    return new internal::lambda_task<Func>(std::forward<Func>(func));
}

// Defined in reactor.cc. Queues the task on the reactor of the calling thread.
void schedule(task* t) noexcept;

}
