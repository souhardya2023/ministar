/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include <ministar/core/reactor_backend.hh>
#include <ministar/util/log.hh>

#include <array>
#include <cassert>
#include <cerrno>
#include <cstring>
#include <system_error>

#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <unistd.h>

namespace ministar {

static void throw_system_error_on(bool condition, const char* what) {
    if (condition) {
        throw std::system_error(errno, std::system_category(), what);
    }
}

reactor_backend_epoll::reactor_backend_epoll()
    : _epollfd(::epoll_create1(EPOLL_CLOEXEC)) {
    throw_system_error_on(_epollfd == -1, "epoll_create1");
}

reactor_backend_epoll::~reactor_backend_epoll() {
    if (_epollfd != -1) {
        ::close(_epollfd);
    }
}

void reactor_backend_epoll::update_interest(int fd, fd_state& st) {
    int wanted = (st.has_reader ? int(EPOLLIN) : 0) | (st.has_writer ? int(EPOLLOUT) : 0);
    if (wanted == st.events_requested) {
        return;
    }
    ::epoll_event ev{};
    ev.events = wanted;
    ev.data.fd = fd;
    int op = st.events_requested == 0 ? EPOLL_CTL_ADD : (wanted == 0 ? EPOLL_CTL_DEL : EPOLL_CTL_MOD);
    int r = ::epoll_ctl(_epollfd, op, fd, &ev);
    throw_system_error_on(r == -1, "epoll_ctl");
    st.events_requested = wanted;
}

future<> reactor_backend_epoll::get_epoll_future(int fd, int event) {
    auto& st = _fds[fd];
    promise<> pr;
    auto f = pr.get_future();
    if (event == EPOLLIN) {
        assert(!st.has_reader);
        st.readable = std::move(pr);
        st.has_reader = true;
    } else {
        assert(!st.has_writer);
        st.writable = std::move(pr);
        st.has_writer = true;
    }
    try {
        update_interest(fd, st);
    } catch (...) {
        return make_exception_future<>(std::current_exception());
    }
    return f;
}

future<> reactor_backend_epoll::readable(int fd) {
    return get_epoll_future(fd, EPOLLIN);
}

future<> reactor_backend_epoll::writable(int fd) {
    return get_epoll_future(fd, EPOLLOUT);
}

void reactor_backend_epoll::forget(int fd) noexcept {
    auto it = _fds.find(fd);
    if (it == _fds.end()) {
        return;
    }
    if (it->second.events_requested) {
        ::epoll_ctl(_epollfd, EPOLL_CTL_DEL, fd, nullptr);
    }
    _fds.erase(it);
}

bool reactor_backend_epoll::wait_and_process(int timeout_ms) {
    std::array<::epoll_event, 128> events;
    int nr = ::epoll_wait(_epollfd, events.data(), events.size(), timeout_ms);
    if (nr == -1 && errno == EINTR) {
        return false;
    }
    throw_system_error_on(nr == -1, "epoll_wait");
    for (int i = 0; i < nr; ++i) {
        int fd = events[i].data.fd;
        auto it = _fds.find(fd);
        if (it == _fds.end()) {
            continue;
        }
        auto& st = it->second;
        int evt = events[i].events;
        // Errors and hangups wake up both sides, the read or write that follows
        // will see the real error.
        if (evt & (EPOLLERR | EPOLLHUP)) {
            evt |= EPOLLIN | EPOLLOUT;
        }
        if ((evt & EPOLLIN) && st.has_reader) {
            st.has_reader = false;
            std::exchange(st.readable, promise<>()).set_value();
        }
        if ((evt & EPOLLOUT) && st.has_writer) {
            st.has_writer = false;
            std::exchange(st.writable, promise<>()).set_value();
        }
        update_interest(fd, st);
    }
    return nr > 0;
}


wakeup_context::wakeup_context()
    : _epollfd(::epoll_create1(EPOLL_CLOEXEC))
    , _eventfd(::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)) {
    throw_system_error_on(_epollfd == -1 || _eventfd == -1, "wakeup_context");
    ::epoll_event ev{};
    ev.events = EPOLLIN;
    ev.data.fd = _eventfd;
    throw_system_error_on(::epoll_ctl(_epollfd, EPOLL_CTL_ADD, _eventfd, &ev) == -1, "epoll_ctl");
}

wakeup_context::~wakeup_context() {
    ::close(_eventfd);
    ::close(_epollfd);
}

void wakeup_context::signal() noexcept {
    uint64_t one = 1;
    (void)!::write(_eventfd, &one, sizeof(one));
}

bool wakeup_context::wait(int timeout_ms) noexcept {
    ::epoll_event ev;
    int nr = ::epoll_wait(_epollfd, &ev, 1, timeout_ms);
    if (nr == 1) {
        uint64_t v;
        (void)!::read(_eventfd, &v, sizeof(v));
        return true;
    }
    return false;
}

std::unique_ptr<reactor_backend> make_default_backend() {
    return std::make_unique<reactor_backend_epoll>();
}

}
