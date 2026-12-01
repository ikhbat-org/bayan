---
id: L055
title: Monotonicity of `Uptime`
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 028 R14, R16
kind: property
scope: runtime/bayan-rt.c
---

## Statement
For every pair of `Uptime.now()` calls `t1` followed by `t2` in the same process run, `t1 <= t2` always holds. The reading comes from the platform's suspend-including monotonic clock (`CLOCK_BOOTTIME` on Linux, `mach_continuous_time` on macOS, `QueryInterruptTimePrecise` on Windows, each scaled to nanoseconds exactly, R16), which never goes backwards within a run.

## Counterexample looks like
Two readings in one run where the later is less:

```bayan
let a = Uptime.now()
let b = Uptime.now()
// b - a >= 0ns must hold (R14); a run where b < a is the counterexample
```
