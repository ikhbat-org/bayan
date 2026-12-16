---
id: L064
title: No OS lock across a suspend point
status: proposed
release: unscheduled
sources: spec 027 R18
kind: guard
scope:
---

## Statement
No accepted program holds a `Mutex` guard across a suspend point: a guard still alive at `Fiber.yieldNow()`, `Fiber.sleep(for:)`, a channel `send`/`receive`, `join()` or a streamed child operation is an error; `unlock(move this)` is the one early release, and `AsyncMutex<T>` is the type that may be held across one (R18, phase 2).

## Counterexample looks like
A guard alive across a sleep:

```bayan
let m = Mutex<i64>.new(0)
let g = m.lock()
Fiber.sleep(for: 1ms)
unlock(move g)
```

`bayan check` accepting this program, with `g` alive across `Fiber.sleep`, is the counterexample.
