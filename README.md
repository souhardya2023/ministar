# ministar

> **Synthetic repository.** ministar was generated for a research dataset on
> technical debt in C/C++. It mirrors a small part of the design of
> [Seastar](https://github.com/scylladb/seastar) (thread-per-core reactor,
> futures, cross-shard messaging) but is not Seastar and shares no code with it.
> Authors, issues and history are synthetic; author emails end in
> `synthetic.invalid`.

ministar is a small thread-per-core runtime for C++ servers: each core runs
its own reactor, shards talk by message passing, and asynchronous code is
written with futures and continuations.

## Building

```
cmake -B build -G Ninja
ninja -C build
ctest --test-dir build
```

Build with `-DMINISTAR_SANITIZE=ON` for AddressSanitizer and UBSan.

## What is in it

- `core/future.hh`: futures, promises, `then()`, `finally()`, `handle_exception()`
- `core/reactor.hh`: the per-shard event loop, timers, epoll backend
- `core/smp.hh`: shards, `smp::submit_to()`, `smp::invoke_on_all()`
- `core/memory.hh`: per-shard pool allocator, `temporary_buffer`
- `net/api.hh`: TCP sockets on top of the POSIX stack; shard 0 accepts and
  spreads connections over the shards that listen on the same port
- `core/coroutine.hh`: C++20 coroutines on top of futures (C++20 builds only)
- `http/`: a minimal HTTP/1.1 server and client, see `apps/httpd_demo.cc`

## Language standard

ministar builds as C++20 by default and still supports C++17
(`-DMINISTAR_CXX_STANDARD=17`); coroutine support is left out of C++17 builds.

## Licence

Apache License 2.0.
