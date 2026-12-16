---
id: L056
title: `Uptime` addition and subtraction inverse
status: retired
enacted: 2026-12-01
release: unscheduled
sources: spec 028 R15
kind: property
scope: src/semantics/express3.byn, src/emitter/cprint/builtin.byn
proof: tests/cases/run/l056-uptime-inverse.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'run/l056-'
---

## Statement
For every `Uptime` `t` and every `Duration` `d` where `t + d` does not overflow, `(t + d) - t` always equals `d` and `(t + d) - d` always equals `t` (R15).

## Counterexample looks like
An `Uptime` and a `Duration` whose sum does not overflow, yet the inverse fails:

```bayan
let t = Uptime.now()
let d = 500ms
(t + d) - t == d    // must be true
(t + d) - d == t    // must be true
```

a pair where either comparison is `false`.

## Proof notes
Mutation: bound every `Uptime ± Duration` in `uptimeBinary` (src/semantics/express3.byn) as `+`; run/l056-uptime-inverse failed at its first nonzero row, `row 1: d 1 ns, (t + d) - t 1 ns, (t + d) - d == t false`, and later rows trapped on overflow.

## History
retired 2026-12-07: merged into L055
