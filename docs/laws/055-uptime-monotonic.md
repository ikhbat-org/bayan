---
id: L055
title: Monotonicity of `Uptime`
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 028 R14
kind: property
scope: runtime/bayan-rt.c, src/semantics/express3.byn, src/emitter/cprint/builtin.byn
proof: tests/cases/run/l055-uptime-monotonic.byn
check: bash runtime/tests/run.sh && bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'run/l055-' && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'run/l056-'
---

## Statement
Uptime keeps its clock and its algebra, in two parts:

1. For every pair of `Uptime.now()` calls `t1` followed by `t2` in the same process run, on every target that compiles `Uptime.now()`, `t1 <= t2` always holds.

2. For every `Uptime` `t` and every `Duration` `d` where `t + d` does not overflow, `(t + d) - t` always equals `d` and `(t + d) - d` always equals `t` (R15).

## Counterexample looks like
Any of the following.

1. Two readings in one run where the later is less:

```bayan
let a = Uptime.now()
let b = Uptime.now()
// b - a >= 0ns must hold (R14); a run where b < a is the counterexample
```

2. An `Uptime` and a `Duration` whose sum does not overflow, yet the inverse fails:

```bayan
let t = Uptime.now()
let d = 500ms
(t + d) - t == d    // must be true
(t + d) - d == t    // must be true
```

a pair where either comparison is `false`.

## Proof notes
Mutation: negated the macOS `byn_uptime_now` return in runtime/bayan-rt.c (and regenerated src/driver/runtime.byn); run/l055-uptime-monotonic printed `reading 0 went back by 42 ns` instead of `readings 100000 decreases 0`, and runtime/tests/uptime-clock.c failed with `bracket: before 2874724098945000 reading -2874724098956916 after 2874724098956958`.

## Revision (draft, 2026-12-01)
Proposed by Neon (2026-11-29 review), drafted for the owner; not enacted. The earlier text also named the platform clocks and said each is "suspend-including" and "scaled to nanoseconds exactly" (R16); neither can be observed by a test in CI (no suspend, and `mach_continuous_time` scaling truncates). The clock list moves to L058; this law keeps monotonicity only, and `sources` drops R16.
