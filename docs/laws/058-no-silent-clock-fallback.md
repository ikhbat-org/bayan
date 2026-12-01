---
id: L058
title: No silent clock fallback
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 028 R16
kind: guard
scope: src/semantics/compile.byn, runtime/bayan-rt.c
proof: src/semantics/compile-t29.test.byn
check: bash scripts/ci/uptime-guard-check.sh && bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test --package src src/semantics --only 'L058:'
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

## Proof notes
Mutation: changed the allowlist in `checkUptimeTarget` (src/semantics/compile.byn) to `return if os is not "wasi"`; the `L058:` test failed at compile-t29.test.byn:237 for target `plain`, which compiled with no BYN4003.
Mutation: added an `#else` `byn_uptime_now` on `CLOCK_MONOTONIC` after the `_WIN32` branch of runtime/bayan-rt.c; scripts/ci/uptime-guard-check.sh exited 1 with `4557: byn_uptime_now defined under "#else" (line 4556), not a platform guard`.
