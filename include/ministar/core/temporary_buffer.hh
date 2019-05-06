/*
 * This file is open source software, licensed to you under the terms
 * of the Apache License, Version 2.0 (the "License").
 *
 * Copyright (C) 2019 ministar authors (synthetic project)
 */

#pragma once

#include <algorithm>
#include <cassert>
#include <cstring>
#include <memory>
#include <string_view>

#include <ministar/core/memory.hh>

namespace ministar {

/// A buffer of bytes owned by one shard, usually holding data read from a
/// socket. Sharing a buffer shares the underlying memory, not a copy.
template <typename CharType = char>
class temporary_buffer {
    static_assert(sizeof(CharType) == 1, "must buffer stream of bytes");

    struct deleter {
        void operator()(CharType* p) const noexcept { memory::free(p); }
    };
    std::shared_ptr<CharType> _storage;
    CharType* _buffer = nullptr;
    size_t _size = 0;
public:
    temporary_buffer() noexcept = default;
    explicit temporary_buffer(size_t size)
        : _storage(size ? static_cast<CharType*>(memory::allocate(size)) : nullptr, deleter())
        , _buffer(_storage.get())
        , _size(size) {
    }
    temporary_buffer(const CharType* src, size_t size) : temporary_buffer(size) {
        if (size) {
            std::memcpy(_buffer, src, size);
        }
    }
    static temporary_buffer copy_of(std::string_view s) {
        return temporary_buffer(reinterpret_cast<const CharType*>(s.data()), s.size());
    }

    temporary_buffer(temporary_buffer&& x) noexcept
        : _storage(std::move(x._storage)), _buffer(std::exchange(x._buffer, nullptr)), _size(std::exchange(x._size, 0)) {}
    temporary_buffer& operator=(temporary_buffer&& x) noexcept {
        if (this != &x) {
            _storage = std::move(x._storage);
            _buffer = std::exchange(x._buffer, nullptr);
            _size = std::exchange(x._size, 0);
        }
        return *this;
    }
    temporary_buffer(const temporary_buffer&) = delete;

    const CharType* get() const noexcept { return _buffer; }
    CharType* get_write() noexcept { return _buffer; }
    const CharType* begin() const noexcept { return _buffer; }
    const CharType* end() const noexcept { return _buffer + _size; }
    size_t size() const noexcept { return _size; }
    bool empty() const noexcept { return _size == 0; }
    explicit operator bool() const noexcept { return _size; }
    CharType operator[](size_t pos) const noexcept { return _buffer[pos]; }

    void trim_front(size_t pos) noexcept {
        assert(pos <= _size);
        _buffer += pos;
        _size -= pos;
    }
    void trim(size_t pos) noexcept {
        assert(pos <= _size);
        _size = pos;
    }
    temporary_buffer share() const {
        return share(0, _size);
    }
    temporary_buffer share(size_t pos, size_t len) const {
        assert(pos + len <= _size);
        temporary_buffer ret;
        ret._storage = _storage;
        ret._buffer = _buffer + pos;
        ret._size = len;
        return ret;
    }
    temporary_buffer clone() const {
        return temporary_buffer(_buffer, _size);
    }
    std::string_view view() const noexcept {
        return std::string_view(reinterpret_cast<const char*>(_buffer), _size);
    }
};

}
