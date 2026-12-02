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

## Proof notes
Gap (merge of dev's revision draft, 2026-12-02): `scripts/ci/uptime-guard-check.sh` checks only that every `byn_uptime_now` definition sits under one of the three guards; it does not yet check which clock each one calls. Extending it is in work/todo.md.
Mutation: changed the allowlist in `checkUptimeTarget` (src/semantics/compile.byn) to `return if os is not "wasi"`; the `L058:` test failed at compile-t29.test.byn:237 for target `plain`, which compiled with no BYN4003.
Mutation: added an `#else` `byn_uptime_now` on `CLOCK_MONOTONIC` after the `_WIN32` branch of runtime/bayan-rt.c; scripts/ci/uptime-guard-check.sh exited 1 with `4557: byn_uptime_now defined under "#else" (line 4556), not a platform guard`.

## Revision (draft, 2026-12-01)
Proposed by Neon (2026-11-29 review), drafted for the owner; not enacted. The earlier text named only a forbidden example (`QueryPerformanceCounter`) without the allowed calls; this text lists the one clock per platform (moved here from L055) and names the forbidden alternatives. The task references (T33, T67) are dropped from the statement.
