# Changelog

## 0.3.0 (2019-06-17)

- memory: per-shard pool allocator
- smp: initialise the memory pool of every shard at start-up
- core: input_stream and output_stream
- net: socket_address
- net: POSIX TCP stack
- tests: smp, memory and socket tests
- README: mention memory and net

## 0.2.1 (2019-04-16)

- reactor: do not pass a negative timeout to epoll_wait

## 0.2.0 (2019-04-02)

- core: add sleep() and abort_source
- tests: timer and loop tests

## 0.1.0 (2019-02-25)

- Initial import: futures and promises
- util: add a minimal logger
- core: reactor with epoll backend and timers
- core: loop helpers and do_with()
- core: smp, one reactor thread per shard
- tests: add a small test runner and future tests

