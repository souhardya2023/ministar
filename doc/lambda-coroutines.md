# Lambda coroutines and continuations

A lambda that is a coroutine keeps its captures in the lambda object, not in
the coroutine frame. The frame only holds a pointer to the lambda (`this`).

When such a lambda is passed to `then()`, the continuation owns the lambda and
destroys it as soon as the call returns, which is at the first suspension point
of the coroutine. Everything the coroutine touches through its captures after
that is a use-after-free:

```cpp
future<> f() {
    return g().then([x = std::string("hello")] () -> future<> {
        co_await sleep(1ms);
        std::cout << x;  // x is gone
    });
}
```

Mitigations, in order of preference:

1. Do not capture; pass values as parameters, which live in the frame.
2. Turn the caller into a coroutine and wrap the lambda with
   `coroutine::lambda`, so it stays in the caller's frame:

   ```cpp
   co_await g().then(coroutine::lambda([x] () -> future<> { ... }));
   ```

There is no general fix inside ministar: the lambda object belongs to the
caller, and the language gives no hook to move it into the frame.
