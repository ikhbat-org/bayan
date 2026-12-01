---
id: L058
title: No silent clock fallback
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 028 R16
kind: guard
scope: src/semantics/compile.byn, runtime/bayan-rt.c
---

## Statement
A compilation target without a suspend-including monotonic clock always fails to compile a call to `Uptime.now()` with BYN4003 ("target `{0}` has no monotonic clock that counts suspend time"), and never silently substitutes a different clock: the allowlist is exactly the OS names `linux`, `macos` and `windows` (a null target means the host; `wasm32` splits to `wasi` and fails), and `byn_uptime_now` has no definition outside its `__linux__`, `__APPLE__` and `_WIN32` guards (R16, tasks T33 and T67).

## Counterexample looks like
A program calling `Uptime.now()` compiled for a non-allowlisted target without a diagnostic:

```bayan
import std.time

public Duration since(Uptime start) uses clock {
    return Uptime.now() - start
}
```

`bayan check --target wasm32` writing C for it, or a `byn_uptime_now` definition outside the three platform guards falling back to another clock (for example `QueryPerformanceCounter` on Windows, whose behaviour across sleep is not documented).
