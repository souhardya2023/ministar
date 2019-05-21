/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <ministar/core/future.hh>
#include <ministar/core/temporary_buffer.hh>

namespace ministar {

class data_source_impl {
public:
    virtual ~data_source_impl() = default;
    // An empty buffer means end of stream.
    virtual future<temporary_buffer<char>> get() = 0;
    virtual future<> close() { return make_ready_future<>(); }
};

class data_sink_impl {
public:
    virtual ~data_sink_impl() = default;
    virtual future<> put(temporary_buffer<char> buf) = 0;
    virtual future<> close() = 0;
};

/// Buffered reader over a data source.
class input_stream {
    std::unique_ptr<data_source_impl> _source;
    temporary_buffer<char> _buf;
    bool _eof = false;
public:
    input_stream() = default;
    explicit input_stream(std::unique_ptr<data_source_impl> source) noexcept : _source(std::move(source)) {}
    input_stream(input_stream&&) noexcept = default;
    input_stream& operator=(input_stream&&) noexcept = default;

    /// Returns whatever is available, or an empty buffer at end of stream.
    future<temporary_buffer<char>> read();
    /// Returns exactly n bytes, or fewer at end of stream.
    future<temporary_buffer<char>> read_exactly(size_t n);
    /// Puts back data that the caller read but did not consume.
    void unread(temporary_buffer<char> buf) noexcept;
    bool eof() const noexcept { return _eof; }
    future<> close();
private:
    future<temporary_buffer<char>> read_exactly_part(size_t n, std::string acc);
};

/// Buffered writer over a data sink.
class output_stream {
    std::unique_ptr<data_sink_impl> _sink;
    std::string _buf;
    size_t _size = 8192;
public:
    output_stream() = default;
    output_stream(std::unique_ptr<data_sink_impl> sink, size_t size) noexcept : _sink(std::move(sink)), _size(size) {}
    output_stream(output_stream&&) noexcept = default;
    output_stream& operator=(output_stream&&) noexcept = default;

    future<> write(std::string_view data);
    future<> write(temporary_buffer<char> buf);
    future<> flush();
    future<> close();
};

}
