/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2020 ministar authors (synthetic project)
 */

// Line echo server. Lines are split by a producer and handed to a consumer
// through a stream, mostly to exercise stream<> in a real program.
//
//   ./echo --port 9000 --smp 2

#include <ministar/core/app-template.hh>
#include <ministar/core/do_with.hh>
#include <ministar/core/loop.hh>
#include <ministar/core/stream.hh>
#include <ministar/net/api.hh>
#include <ministar/util/log.hh>

#include <cstdlib>
#include <cstring>

using namespace ministar;

static logger echo_logger("echo");

static future<> handle_connection(connected_socket s) {
    struct conn {
        connected_socket s;
        input_stream in;
        output_stream out;
        stream<std::string> lines;
        std::string partial;
        explicit conn(connected_socket&& fd) : s(std::move(fd)), in(s.input()), out(s.output()) {}
    };
    auto c = std::make_shared<conn>(std::move(s));
    auto sub = std::make_shared<subscription<std::string>>(c->lines.listen([c] (std::string line) {
        return c->out.write(line + "\n").then([c] {
            return c->out.flush();
        });
    }));
    auto done = sub->done();
    return repeat([c] {
        return c->in.read().then([c] (temporary_buffer<char> buf) {
            if (buf.empty()) {
                c->lines.close();
                return make_ready_future<stop_iteration>(stop_iteration::yes);
            }
            c->partial.append(buf.view());
            std::vector<std::string> ready;
            size_t nl;
            while ((nl = c->partial.find('\n')) != std::string::npos) {
                ready.push_back(c->partial.substr(0, nl));
                c->partial.erase(0, nl + 1);
            }
            return do_with(std::move(ready), [c] (std::vector<std::string>& ready) {
                return do_for_each(ready, [c] (std::string& line) {
                    return c->lines.produce(std::move(line));
                });
            }).then([] {
                return stop_iteration::no;
            });
        });
    }).then([done = std::move(done)] () mutable {
        return std::move(done);
    }).finally([c, sub] {
        return c->out.close().handle_exception([] (std::exception_ptr) {});
    });
}

int main(int argc, char** argv) {
    uint16_t port = 9000;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--port") == 0) {
            port = std::atoi(argv[i + 1]);
        }
    }
    return run_app(argc, argv, [port] {
        return smp::invoke_on_all([port] {
            auto ss = std::make_shared<server_socket>(listen(socket_address(0, port)));
            echo_logger.info("shard {} listening on port {}", this_shard_id(), port);
            (void)keep_doing([ss] {
                return ss->accept().then([] (accept_result ar) {
                    (void)handle_connection(std::move(ar.connection)).handle_exception([] (std::exception_ptr ex) {
                        echo_logger.warn("connection failed: {}", ex);
                    });
                });
            });
        }).then([] {
            return keep_doing([] {
                return make_ready_future<>();
            });
        }).then([] {
            return 0;
        });
    });
}
