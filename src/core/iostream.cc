/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#include <ministar/core/iostream.hh>

namespace ministar {

future<temporary_buffer<char>> input_stream::read() {
    if (!_buf.empty()) {
        return make_ready_future<temporary_buffer<char>>(std::move(_buf));
    }
    if (_eof) {
        return make_ready_future<temporary_buffer<char>>();
    }
    return _source->get().then([this] (temporary_buffer<char> buf) {
        _eof = buf.empty();
        return buf;
    });
}

future<temporary_buffer<char>> input_stream::read_exactly(size_t n) {
    if (_buf.size() >= n) {
        auto ret = _buf.share(0, n);
        _buf.trim_front(n);
        return make_ready_future<temporary_buffer<char>>(std::move(ret));
    }
    std::string acc(_buf.view());
    _buf = {};
    return read_exactly_part(n, std::move(acc));
}

future<temporary_buffer<char>> input_stream::read_exactly_part(size_t n, std::string acc) {
    if (acc.size() >= n || _eof) {
        auto ret = temporary_buffer<char>::copy_of(std::string_view(acc).substr(0, n));
        if (acc.size() > n) {
            _buf = temporary_buffer<char>::copy_of(std::string_view(acc).substr(n));
        }
        return make_ready_future<temporary_buffer<char>>(std::move(ret));
    }
    return _source->get().then([this, n, acc = std::move(acc)] (temporary_buffer<char> buf) mutable {
        if (buf.empty()) {
            _eof = true;
        }
        acc.append(buf.view());
        return read_exactly_part(n, std::move(acc));
    });
}

void input_stream::unread(temporary_buffer<char> buf) noexcept {
    _buf = std::move(buf);
}

future<> input_stream::close() {
    return _source ? _source->close() : make_ready_future<>();
}

future<> output_stream::write(std::string_view data) {
    _buf.append(data);
    if (_buf.size() >= _size) {
        return flush();
    }
    return make_ready_future<>();
}

future<> output_stream::write(temporary_buffer<char> buf) {
    return write(buf.view());
}

future<> output_stream::flush() {
    if (_buf.empty()) {
        return make_ready_future<>();
    }
    auto data = temporary_buffer<char>::copy_of(_buf);
    _buf.clear();
    return _sink->put(std::move(data));
}

future<> output_stream::close() {
    return flush().then([this] {
        return _sink->close();
    });
}

}
