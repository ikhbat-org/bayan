---
id: L058
title: No silent clock fallback
status: proposed
release: unscheduled
sources: spec 028 R16
kind: guard
scope: src/semantics/compile.byn, runtime/bayan-rt.c
---

## Statement
A compilation target without a suspend-including monotonic clock always fails to compile a call to `Uptime.now()` with BYN4003 ("target `{0}` has no monotonic clock that counts suspend time"): the allowlist is exactly the OS names `linux`, `macos` and `windows` (a null target means the host; `wasm32` splits to `wasi` and fails). On the allowlisted targets `byn_uptime_now` reads exactly one clock each and no other: `clock_gettime(CLOCK_BOOTTIME, …)` under `__linux__`, `mach_continuous_time` under `__APPLE__`, `QueryInterruptTimePrecise` under `_WIN32`; it has no definition outside those three guards.

## Counterexample looks like
A program calling `Uptime.now()` compiled for a non-allowlisted target without a diagnostic:

```bayan
import std.time

public Duration since(Uptime start) uses clock {
    return Uptime.now() - start
}
```

`bayan check --target wasm32` writing C for it; a `byn_uptime_now` definition outside the three platform guards; or one inside them that calls a clock other than its listed one (for example `QueryPerformanceCounter` or `GetTickCount64` on Windows, `CLOCK_MONOTONIC` on Linux, `mach_absolute_time` on macOS).

## Revision (draft, 2026-12-01)
Proposed by Neon (2026-11-29 review), drafted for the owner; not enacted. The earlier text named only a forbidden example (`QueryPerformanceCounter`) without the allowed calls; this text lists the one clock per platform (moved here from L055) and names the forbidden alternatives. The task references (T33, T67) are dropped from the statement.
