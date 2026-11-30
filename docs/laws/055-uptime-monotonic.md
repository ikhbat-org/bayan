---
id: L055
title: Monotonicity of `Uptime`
status: proposed
release: unscheduled
sources: spec 028 R14
kind: property
scope: runtime/bayan-rt.c
---

## Statement
For every pair of `Uptime.now()` calls `t1` followed by `t2` in the same process run, on every target that compiles `Uptime.now()`, `t1 <= t2` always holds.

## Counterexample looks like
Two readings in one run where the later is less:

```bayan
let a = Uptime.now()
let b = Uptime.now()
// b - a >= 0ns must hold (R14); a run where b < a is the counterexample
```

## Revision (draft, 2026-12-01)
Proposed by Neon (2026-11-29 review), drafted for the owner; not enacted. The earlier text also named the platform clocks and said each is "suspend-including" and "scaled to nanoseconds exactly" (R16); neither can be observed by a test in CI (no suspend, and `mach_continuous_time` scaling truncates). The clock list moves to L058; this law keeps monotonicity only, and `sources` drops R16.
