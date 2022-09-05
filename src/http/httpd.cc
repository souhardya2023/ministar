/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2021 ministar authors (synthetic project)
 */

#include <ministar/http/httpd.hh>
#include <ministar/core/loop.hh>
#include <ministar/core/when_all.hh>
#include <ministar/util/log.hh>

#include <charconv>

namespace ministar::http {

static logger http_logger("httpd");

routes& routes::add(std::string method, std::string path, handler h) {
    _routes[std::move(path)][std::move(method)] = std::move(h);
    return *this;
}

routes& routes::add_sync(std::string method, std::string path, std::function<void (const request&, reply&)> f) {
    return add(std::move(method), std::move(path), [f = std::move(f)] (std::unique_ptr<request> req, std::unique_ptr<reply> rep) {
        f(*req, *rep);
        return make_ready_future<std::unique_ptr<reply>>(std::move(rep));
    });
}

future<std::unique_ptr<reply>> routes::handle(std::unique_ptr<request> req) {
    auto rep = std::make_unique<reply>();
    auto it = _routes.find(req->path);
    if (it == _routes.end()) {
        rep->set_status(reply::status_type::not_found).write_body("text/plain", "not found\n");
        return make_ready_future<std::unique_ptr<reply>>(std::move(rep));
    }
    auto h = it->second.find(req->method);
    if (h == it->second.end()) {
        rep->set_status(reply::status_type::method_not_allowed).write_body("text/plain", "method not allowed\n");
        return make_ready_future<std::unique_ptr<reply>>(std::move(rep));
    }
    return h->second(std::move(req), std::move(rep)).handle_exception([] (std::exception_ptr ex) {
        http_logger.warn("handler failed: {}", ex);
        auto rep = std::make_unique<reply>();
        rep->set_status(reply::status_type::internal_server_error).write_body("text/plain", "internal server error\n");
        return rep;
    });
}

connection::connection(http_server& server, connected_socket fd, socket_address remote)
    : _server(server)
    , _fd(std::move(fd))
    , _remote(remote)
    , _read_buf(_fd.input())
    , _write_buf(_fd.output()) {
    _server._connections.insert(this);
}

connection::~connection() {
    _server._connections.erase(this);
}

void connection::shutdown() {
    _fd.shutdown_input();
}

future<std::unique_ptr<request>> connection::read_one() {
    _parser.reset();
    return repeat([this] {
        return _read_buf.read().then([this] (temporary_buffer<char> buf) {
            if (buf.empty()) {
                _done = true;
                return stop_iteration::yes;
            }
            size_t consumed = 0;
            auto r = _parser.feed(buf.view(), consumed);
            if (r == message_parser::result::need_more) {
                return stop_iteration::no;
            }
            if (consumed < buf.size()) {
                buf.trim_front(consumed);
                _read_buf.unread(std::move(buf));
            }
            if (r == message_parser::result::error) {
                throw std::runtime_error("malformed request");
            }
            return stop_iteration::yes;
        });
    }).then([this] () -> future<std::unique_ptr<request>> {
        if (_done) {
            return make_ready_future<std::unique_ptr<request>>();
        }
        auto req = std::make_unique<request>();
        req->method = _parser.method();
        req->url = _parser.url();
        req->version = _parser.version();
        req->headers = std::move(_parser.headers());
        req->parse_url();
        return read_body(std::move(req));
    });
}

future<std::unique_ptr<request>> connection::read_body(std::unique_ptr<request> req) {
    auto len_str = req->get_header("Content-Length");
    if (len_str.empty()) {
        return make_ready_future<std::unique_ptr<request>>(std::move(req));
    }
    size_t len = 0;
    auto [ptr, ec] = std::from_chars(len_str.data(), len_str.data() + len_str.size(), len);
    if (ec != std::errc() || ptr != len_str.data() + len_str.size()) {
        return make_exception_future<std::unique_ptr<request>>(std::runtime_error("bad Content-Length"));
    }
    if (len > _server.max_content_length()) {
        return make_exception_future<std::unique_ptr<request>>(std::runtime_error("request body too large"));
    }
    return _read_buf.read_exactly(len).then([req = std::move(req), len] (temporary_buffer<char> body) mutable {
        if (body.size() != len) {
            throw std::runtime_error("connection closed in request body");
        }
        req->content = std::string(body.view());
        return std::move(req);
    });
}

future<> connection::write_reply(std::unique_ptr<reply> rep) {
    auto& r = *rep;
    return r.write_reply_headers(_write_buf).then([this, &r] {
        return _write_buf.write(r.content);
    }).then([this] {
        return _write_buf.flush();
    }).finally([rep = std::move(rep)] {});
}

future<> connection::process() {
    return do_until([this] { return _done; }, [this] {
        return read_one().then([this] (std::unique_ptr<request> req) {
            if (!req) {
                return make_ready_future<>();
            }
            bool keep_alive = req->keep_alive() && !_server._stopping;
            ++_server._requests_served;
            return _server._routes.handle(std::move(req)).then([this, keep_alive] (std::unique_ptr<reply> rep) {
                if (!keep_alive) {
                    rep->headers["Connection"] = "close";
                    _done = true;
                }
                return write_reply(std::move(rep));
            });
        });
    }).then_wrapped([this] (future<> f) {
        if (f.failed()) {
            http_logger.debug("connection from {} ended: {}", _remote, f.get_exception());
        }
        return _write_buf.close().handle_exception([] (std::exception_ptr) {});
    });
}

socket_address http_server::listen(socket_address sa, listen_options opts) {
    _listeners.push_back(ministar::listen(sa, opts));
    auto bound = _listeners.back().local_address();
    _accept_loops.push_back(do_accepts(_listeners.size() - 1));
    return bound;
}

future<> http_server::do_accepts(size_t which) {
    return repeat([this, which] {
        return _listeners[which].accept().then([this] (accept_result ar) {
            ++_connections_accepted;
            if (_connections.size() >= _max_connections) {
                http_logger.warn("too many connections ({}), closing the one from {}", _connections.size(), ar.remote_address);
                return stop_iteration::no;
            }
            auto conn = std::make_unique<connection>(*this, std::move(ar.connection), ar.remote_address);
            // FIXME: future is discarded
            (void)with_gate(_task_gate, [conn = std::move(conn)] () mutable {
                auto& c = *conn;
                return c.process().finally([conn = std::move(conn)] {});
            });
            return stop_iteration::no;
        }).handle_exception([this] (std::exception_ptr ex) {
            if (_stopping) {
                return stop_iteration::yes;
            }
            http_logger.warn("accept failed: {}", ex);
            return stop_iteration::no;
        });
    });
}

future<> http_server::stop() {
    _stopping = true;
    for (auto& l : _listeners) {
        l.abort_accept();
    }
    for (auto* c : _connections) {
        c->shutdown();
    }
    return when_all_succeed(std::move(_accept_loops)).then([this] {
        return _task_gate.close();
    });
}

}
