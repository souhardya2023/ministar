/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <cassert>
#include <exception>
#include <functional>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>

#include <ministar/core/task.hh>

namespace ministar {

template <typename T = void>
class future;

template <typename T = void>
class promise;

class broken_promise : public std::logic_error {
public:
    broken_promise() : std::logic_error("broken promise") {}
};

namespace internal {

template <typename T>
struct value_holder { using type = T; };

template <>
struct value_holder<void> { using type = std::monostate; };

template <typename T>
using value_t = typename value_holder<T>::type;

template <typename T>
struct future_shared_state {
    // index 0: not resolved yet, 1: value, 2: exception
    std::variant<std::monostate, value_t<T>, std::exception_ptr> st;
    task* continuation = nullptr;

    bool available() const noexcept { return st.index() != 0; }
    bool failed() const noexcept { return st.index() == 2; }

    void wake() noexcept {
        if (continuation) {
            auto* t = std::exchange(continuation, nullptr);
            schedule(t);
        }
    }
    template <typename... A>
    void set_value(A&&... a) {
        assert(!available());
        st.template emplace<1>(std::forward<A>(a)...);
        wake();
    }
    void set_exception(std::exception_ptr ex) noexcept {
        assert(!available());
        st.template emplace<2>(std::move(ex));
        wake();
    }
};

template <typename T>
struct is_future : std::false_type {};

template <typename T>
struct is_future<future<T>> : std::true_type {};

template <typename Func, typename T>
struct call_result { using type = std::invoke_result_t<Func, T&&>; };

template <typename Func>
struct call_result<Func, void> { using type = std::invoke_result_t<Func>; };

template <typename Func, typename T>
using call_result_t = typename call_result<Func, T>::type;

} // namespace internal

template <typename T = void, typename... A>
future<T> make_ready_future(A&&... value);

template <typename T = void>
future<T> make_exception_future(std::exception_ptr ex) noexcept;

template <typename T = void, typename Exception>
future<T> make_exception_future(Exception&& ex) noexcept {
    return make_exception_future<T>(std::make_exception_ptr(std::forward<Exception>(ex)));
}

/// Converts the return value of a callable into a future, so that callers can
/// treat every continuation the same way.
template <typename T>
struct futurize {
    using type = future<T>;
    template <typename Func, typename... A>
    static type invoke(Func&& func, A&&... args) noexcept {
        try {
            return make_ready_future<T>(std::invoke(std::forward<Func>(func), std::forward<A>(args)...));
        } catch (...) {
            return make_exception_future<T>(std::current_exception());
        }
    }
};

template <>
struct futurize<void> {
    using type = future<>;
    template <typename Func, typename... A>
    static type invoke(Func&& func, A&&... args) noexcept;
};

template <typename T>
struct futurize<future<T>> {
    using type = future<T>;
    template <typename Func, typename... A>
    static type invoke(Func&& func, A&&... args) noexcept {
        try {
            return std::invoke(std::forward<Func>(func), std::forward<A>(args)...);
        } catch (...) {
            return make_exception_future<T>(std::current_exception());
        }
    }
};

template <typename T>
using futurize_t = typename futurize<T>::type;

template <typename T>
class promise {
    std::shared_ptr<internal::future_shared_state<T>> _state;
    bool _future_retrieved = false;
public:
    promise() : _state(std::make_shared<internal::future_shared_state<T>>()) {}
    promise(promise&& x) noexcept = default;
    promise& operator=(promise&& x) noexcept {
        if (this != &x) {
            abandon();
            _state = std::move(x._state);
            _future_retrieved = x._future_retrieved;
        }
        return *this;
    }
    promise(const promise&) = delete;
    ~promise() { abandon(); }

    future<T> get_future() noexcept;

    template <typename... A>
    void set_value(A&&... a) {
        if (_state) {
            _state->set_value(std::forward<A>(a)...);
            _state.reset();
        }
    }
    void set_exception(std::exception_ptr ex) noexcept {
        if (_state) {
            _state->set_exception(std::move(ex));
            _state.reset();
        }
    }
    template <typename Exception>
    void set_exception(Exception&& e) noexcept {
        set_exception(std::make_exception_ptr(std::forward<Exception>(e)));
    }
private:
    void abandon() noexcept {
        if (_state && !_state->available() && _future_retrieved) {
            _state->set_exception(std::make_exception_ptr(broken_promise()));
        }
        _state.reset();
    }
    template <typename U>
    friend class future;
};

template <typename T>
class [[nodiscard]] future {
    using state_type = internal::future_shared_state<T>;
    std::shared_ptr<state_type> _state;

    explicit future(std::shared_ptr<state_type> st) noexcept : _state(std::move(st)) {}
public:
    using value_type = T;

    future() noexcept = default;
    future(future&&) noexcept = default;
    future& operator=(future&&) noexcept = default;
    future(const future&) = delete;
    future& operator=(const future&) = delete;

    bool valid() const noexcept { return bool(_state); }
    bool available() const noexcept { return _state && _state->available(); }
    bool failed() const noexcept { return _state && _state->failed(); }

    /// Returns the value of a resolved future, or throws its exception.
    /// The future must be available; this is not a blocking call.
    internal::value_t<T> get() {
        assert(available());
        auto st = std::move(_state);
        if (st->failed()) {
            std::rethrow_exception(std::get<2>(st->st));
        }
        return std::move(std::get<1>(st->st));
    }

    std::exception_ptr get_exception() noexcept {
        assert(failed());
        auto st = std::move(_state);
        return std::get<2>(st->st);
    }

    void ignore_ready_future() noexcept {
        _state.reset();
    }

    /// Runs func on the value once the future resolves. When the future is
    /// already resolved, func runs immediately (ready-future fast path).
    template <typename Func>
    auto then(Func&& func) noexcept {
        using result = internal::call_result_t<Func, T>;
        using fut = futurize_t<result>;
        if (available()) {
            if (failed()) {
                return make_exception_future<typename fut::value_type>(get_exception());
            }
            return call_with_value<result>(std::forward<Func>(func));
        }
        promise<typename fut::value_type> pr;
        auto f = pr.get_future();
        schedule_continuation([pr = std::move(pr), func = std::forward<Func>(func)] (future<T> self) mutable {
            if (self.failed()) {
                pr.set_exception(self.get_exception());
            } else {
                self.template call_with_value<result>(std::move(func)).forward_to(std::move(pr));
            }
        });
        return f;
    }

    /// Like then(), but func receives the future itself, so it can look at
    /// both the value and the exception.
    template <typename Func>
    auto then_wrapped(Func&& func) noexcept {
        using result = std::invoke_result_t<Func, future<T>&&>;
        using fut = futurize_t<result>;
        if (available()) {
            return futurize<result>::invoke(std::forward<Func>(func), std::move(*this));
        }
        promise<typename fut::value_type> pr;
        auto f = pr.get_future();
        schedule_continuation([pr = std::move(pr), func = std::forward<Func>(func)] (future<T> self) mutable {
            futurize<result>::invoke(std::move(func), std::move(self)).forward_to(std::move(pr));
        });
        return f;
    }

    /// Runs func after the future resolves, whatever the outcome, and then
    /// passes the original result on.
    template <typename Func>
    future<T> finally(Func&& func) noexcept {
        return then_wrapped([func = std::forward<Func>(func)] (future<T> f) mutable {
            using inner_result = std::invoke_result_t<Func>;
            return futurize<inner_result>::invoke(std::move(func)).then_wrapped([f = std::move(f)] (auto inner) mutable {
                if (inner.failed()) {
                    f.ignore_ready_future();
                    return make_exception_future<T>(inner.get_exception());
                }
                inner.ignore_ready_future();
                return std::move(f);
            });
        });
    }

    template <typename Func>
    future<T> handle_exception(Func&& func) noexcept {
        return then_wrapped([func = std::forward<Func>(func)] (future<T> f) mutable -> future<T> {
            if (!f.failed()) {
                return f;
            }
            using result = std::invoke_result_t<Func, std::exception_ptr>;
            return futurize<result>::invoke(std::move(func), f.get_exception());
        });
    }

    future<> discard_result() noexcept {
        return then([] (auto&&...) {});
    }

    void forward_to(promise<T>&& pr) noexcept {
        if (available()) {
            if (failed()) {
                pr.set_exception(get_exception());
            } else if constexpr (std::is_void_v<T>) {
                ignore_ready_future();
                pr.set_value();
            } else {
                pr.set_value(get());
            }
            return;
        }
        schedule_continuation([pr = std::move(pr)] (future<T> self) mutable {
            self.forward_to(std::move(pr));
        });
    }

    // Used by the coroutine glue: resume the given task once resolved.
    void set_continuation(task* t) noexcept {
        assert(_state && !_state->continuation);
        if (_state->available()) {
            schedule(t);
        } else {
            _state->continuation = t;
        }
    }

private:
    template <typename Func>
    void schedule_continuation(Func&& func) noexcept {
        auto st = _state;
        _state->continuation = make_task([st = std::move(st), func = std::forward<Func>(func)] () mutable {
            func(future<T>(std::move(st)));
        });
        _state.reset();
    }

    template <typename Result, typename Func>
    futurize_t<Result> call_with_value(Func&& func) noexcept {
        if constexpr (std::is_void_v<T>) {
            ignore_ready_future();
            return futurize<Result>::invoke(std::forward<Func>(func));
        } else {
            return futurize<Result>::invoke(std::forward<Func>(func), get());
        }
    }

    template <typename U>
    friend class future;
    template <typename U>
    friend class promise;
    template <typename U, typename... A>
    friend future<U> make_ready_future(A&&... value);
    template <typename U>
    friend future<U> make_exception_future(std::exception_ptr ex) noexcept;
};

template <typename T>
future<T> promise<T>::get_future() noexcept {
    assert(!_future_retrieved && _state);
    _future_retrieved = true;
    return future<T>(_state);
}

template <typename T, typename... A>
future<T> make_ready_future(A&&... value) {
    auto st = std::make_shared<internal::future_shared_state<T>>();
    st->set_value(std::forward<A>(value)...);
    return future<T>(std::move(st));
}

template <typename T>
future<T> make_exception_future(std::exception_ptr ex) noexcept {
    auto st = std::make_shared<internal::future_shared_state<T>>();
    st->set_exception(std::move(ex));
    return future<T>(std::move(st));
}

template <typename Func, typename... A>
futurize<void>::type futurize<void>::invoke(Func&& func, A&&... args) noexcept {
    try {
        std::invoke(std::forward<Func>(func), std::forward<A>(args)...);
        return make_ready_future<>();
    } catch (...) {
        return make_exception_future<>(std::current_exception());
    }
}

/// Calls func and converts whatever it returns (or throws) into a future.
template <typename Func, typename... A>
auto futurize_invoke(Func&& func, A&&... args) noexcept {
    using result = std::invoke_result_t<Func, A&&...>;
    return futurize<result>::invoke(std::forward<Func>(func), std::forward<A>(args)...);
}

}
