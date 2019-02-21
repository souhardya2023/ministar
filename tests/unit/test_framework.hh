/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

// A minimal test runner: every test case is a function returning future<>,
// run on shard 0 of a reactor started with the options on the command line.

#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <ministar/core/app-template.hh>
#include <ministar/core/future.hh>
#include <ministar/core/loop.hh>
#include <ministar/util/log.hh>

namespace ministar::testing {

struct test_case {
    std::string name;
    std::function<future<> ()> func;
};

inline std::vector<test_case>& registry() {
    static std::vector<test_case> tests;
    return tests;
}

struct registrar {
    registrar(std::string name, std::function<future<> ()> func) {
        registry().push_back(test_case{std::move(name), std::move(func)});
    }
};

class check_failed : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

inline int run_all(int argc, char** argv) {
    return run_app(argc, argv, [] {
        auto failures = std::make_shared<int>(0);
        return do_for_each(registry(), [failures] (test_case& tc) {
            return futurize_invoke(tc.func).then_wrapped([failures, &tc] (future<> f) {
                if (f.failed()) {
                    ++*failures;
                    std::cerr << "FAIL " << tc.name << ": " << f.get_exception() << "\n";
                } else {
                    f.ignore_ready_future();
                    std::cerr << "ok   " << tc.name << "\n";
                }
            });
        }).then([failures] {
            std::cerr << registry().size() - *failures << "/" << registry().size() << " passed\n";
            return *failures ? 1 : 0;
        });
    });
}

}

#define MINISTAR_TEST_CASE(name) \
    static ::ministar::future<> name(); \
    static ::ministar::testing::registrar name##_registrar(#name, name); \
    static ::ministar::future<> name()

#define MINISTAR_CHECK(cond) \
    do { \
        if (!(cond)) { \
            std::ostringstream _out; \
            _out << __FILE__ << ":" << __LINE__ << ": check failed: " #cond; \
            throw ::ministar::testing::check_failed(_out.str()); \
        } \
    } while (0)

#define MINISTAR_CHECK_EQUAL(a, b) \
    do { \
        auto&& _a = (a); \
        auto&& _b = (b); \
        if (!(_a == _b)) { \
            std::ostringstream _out; \
            _out << __FILE__ << ":" << __LINE__ << ": " #a " == " #b " failed: " << _a << " != " << _b; \
            throw ::ministar::testing::check_failed(_out.str()); \
        } \
    } while (0)

#define MINISTAR_TEST_MAIN() \
    int main(int argc, char** argv) { \
        return ::ministar::testing::run_all(argc, argv); \
    }
