# Changelog

## 1.5.0 (2023-03-06)

- build: require C++20
- shared_mutex: use coroutines in with_shared() and with_lock()
- parallel_for_each: take any range
- stream: drop the ready-future special case
- random_token: return an empty token for zero bytes

## 1.4.1 (2022-09-06)

- http: limit the size of request headers
- httpd: cap the number of open connections

## 1.4.0 (2022-08-22)

- posix-stack: implement nodelay and keepalive options
- reactor: wake up through the backend's epoll
- coroutine: work around broken handle destroy in await_suspend
- posix-stack: log progress of moved connections

## 1.3.0 (2022-04-04)

- core: variadic do_with()
- sleep_abortable: use do_with()
- smp: initialise shard memory before the shard runs
- http: send a Host header from the client when none was set

## 1.2.0 (2021-11-22)

- http: request/reply types and an incremental parser
- http: server with routes
- http: minimal client
- http: in-memory sessions
- tests: http parser, server and client
- apps: httpd_demo
- posix-stack: trace accepted connections and count the ones moved

## 1.1.0 (2021-06-28)

- smp: apply options on each shard
- core: parallel_for_each()

## 1.0.1 (2021-03-23)

- tests: check submit_to() ordering without a mutex

## 1.0.0 (2021-03-08)

- std-compat: work around g++ ICE with source_location in coroutines
- coroutine: explain and mitigate the lambda coroutine fiasco
- net: bind the local address in connect()

## 0.9.0 (2020-10-26)

- core: C++20 coroutine support
- tests: coroutine tests
- shared_mutex: keep func alive until its future resolves

## 0.8.0 (2020-07-06)

- core: stream and subscription
- apps: line echo server
- stream: keep ready values in the same task
- reactor: sleep on an eventfd when idle

## 0.7.1 (2020-04-07)

- socket_address: reject ports above 65535

## 0.7.0 (2020-03-23)

- core: sleep_abortable()
- tests: abort_source and sleep_abortable

## 0.6.0 (2020-02-10)

- future: mark future [[nodiscard]]
- posix-stack: count accepted connections

## 0.5.0 (2019-10-28)

- smp: parse options in one place, add --task-quota-us
- core: shared_mutex with with_shared() and with_lock()

## 0.4.1 (2019-08-29)

- semaphore: do not let wait() jump the queue

## 0.4.0 (2019-08-19)

- core: gate and semaphore
- tests: gate, semaphore and when_all_succeed
- tests: check that submit_to() calls run after the caller's code
- smp: add --lock-memory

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

