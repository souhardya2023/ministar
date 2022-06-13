/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include "test_framework.hh"

#include <ministar/core/loop.hh>
#include <ministar/core/smp.hh>
#include <ministar/net/api.hh>
#include <ministar/net/posix-stack.hh>

using namespace ministar;

namespace {

struct conn {
    connected_socket s;
    input_stream in;
    output_stream out;
    std::string data;
    explicit conn(connected_socket&& fd) : s(std::move(fd)), in(s.input()), out(s.output()) {}
};

// Echoes one message per connection and closes it.
future<> echo_once(connected_socket s) {
    auto c = std::make_shared<conn>(std::move(s));
    return c->in.read().then([c] (temporary_buffer<char> buf) {
        return c->out.write(std::move(buf));
    }).then([c] {
        return c->out.close();
    });
}

future<std::string> send_and_receive(socket_address addr, std::string msg) {
    return connect(addr).then([msg = std::move(msg)] (connected_socket s) {
        auto c = std::make_shared<conn>(std::move(s));
        return c->out.write(msg).then([c] {
            return c->out.flush();
        }).then([c] {
            return repeat([c] {
                return c->in.read().then([c] (temporary_buffer<char> buf) {
                    if (buf.empty()) {
                        return stop_iteration::yes;
                    }
                    c->data.append(buf.view());
                    return stop_iteration::no;
                });
            });
        }).then([c] {
            return c->data;
        });
    });
}

}

MINISTAR_TEST_CASE(test_socket_address_parse) {
    auto sa = socket_address::parse("127.0.0.1:8080");
    MINISTAR_CHECK_EQUAL(sa.port(), 8080);
    MINISTAR_CHECK_EQUAL(sa.ip(), 0x7f000001u);
    MINISTAR_CHECK_EQUAL(sa.to_string(), "127.0.0.1:8080");
    try {
        socket_address::parse("nope");
        MINISTAR_CHECK(false);
    } catch (const std::invalid_argument&) {
    }
    return make_ready_future<>();
}

MINISTAR_TEST_CASE(test_echo_loopback) {
    auto ss = std::make_shared<server_socket>(listen(ipv4_loopback(0)));
    auto addr = ss->local_address();
    auto served = ss->accept().then([] (accept_result ar) {
        return echo_once(std::move(ar.connection));
    });
    return send_and_receive(addr, "ping").then([served = std::move(served), ss] (std::string reply) mutable {
        MINISTAR_CHECK_EQUAL(reply, "ping");
        return std::move(served);
    });
}

MINISTAR_TEST_CASE(test_connections_spread_over_shards) {
    if (smp::count < 2) {
        return make_ready_future<>();
    }
    auto addr = ipv4_loopback(0);
    auto ss = std::make_shared<server_socket>(listen(addr));
    auto port = ss->local_address().port();
    // The other shards get the connections shard 0 hands over.
    return smp::invoke_on_all([port] {
        if (this_shard_id() == 0) {
            return make_ready_future<>();
        }
        auto ap = std::make_shared<server_socket>(listen(ipv4_loopback(port)));
        // Serve one connection, then go away.
        (void)ap->accept().then([ap] (accept_result ar) {
            return echo_once(std::move(ar.connection));
        }).finally([ap] {});
        return make_ready_future<>();
    }).then([ss, port] {
        // Shard 0 keeps the first connection and hands the second one to
        // shard 1. Its next accept() then waits until we abort it.
        auto server = ss->accept().then([ss] (accept_result ar) {
            auto served = echo_once(std::move(ar.connection));
            auto rest = ss->accept().then_wrapped([] (future<accept_result> f) {
                f.ignore_ready_future();
            });
            return served.then([rest = std::move(rest)] () mutable {
                return std::move(rest);
            });
        });
        auto a = send_and_receive(ipv4_loopback(port), "one");
        auto b = send_and_receive(ipv4_loopback(port), "two");
        return a.then([b = std::move(b)] (std::string ra) mutable {
            return b.then([ra = std::move(ra)] (std::string rb) {
                MINISTAR_CHECK_EQUAL(ra + rb, "onetwo");
            });
        }).then([server = std::move(server), ss] () mutable {
            ss->abort_accept();
            return std::move(server);
        });
    });
}

MINISTAR_TEST_CASE(test_socket_options) {
    auto ss = std::make_shared<server_socket>(listen(ipv4_loopback(0)));
    auto addr = ss->local_address();
    auto accepted = ss->accept();
    return connect(addr).then([accepted = std::move(accepted), ss] (connected_socket s) mutable {
        s.set_nodelay(true);
        MINISTAR_CHECK(s.get_nodelay());
        s.set_keepalive(true);
        MINISTAR_CHECK(s.get_keepalive());
        s.set_keepalive(false);
        MINISTAR_CHECK(!s.get_keepalive());
        return std::move(accepted).then([] (accept_result) {});
    });
}

MINISTAR_TEST_MAIN()
