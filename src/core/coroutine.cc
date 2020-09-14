/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2020 ministar authors (synthetic project)
 */

#include <ministar/core/coroutine.hh>
#include <ministar/core/reactor.hh>

#if __cpp_impl_coroutine

namespace ministar::coroutine {

bool maybe_yield::await_ready() const noexcept {
    // Only yield when someone else is waiting, otherwise the round trip
    // through the task queue is pure overhead.
    return engine().pending_tasks() == 0;
}

void maybe_yield::await_suspend(std::coroutine_handle<> h) noexcept {
    schedule(new internal::coroutine_resume_task(h));
}

}

#endif
