---
id: L054
title: Rounding bracket
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 028 R8
kind: property
scope: src/semantics/calls2.byn, src/emitter/cprint/expr.byn, src/semantics/conversions.byn, src/emitter/cprint/builtin.byn
proof: tests/cases/run/l054-rounding-bracket.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'run/l054-' && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'run/l053-'
---

## Statement
Unit rounding is exact, in two parts (the round trip is the corollary of the bracket on exact multiples):

1. For every unit value `x` and every coarser unit `U` in its family, with `f = x.floor<U>()`, `c = x.ceiling<U>()` and `r = x.rounded<U>()`, and `k` the factor between `U` and `x`'s unit: `f` is the greatest `U` value not above `x`, `c` the least `U` value not below `x`, so `c - f` is `U(0)` when `x` is a whole multiple of `k` and `U(1)` otherwise; and `r` is `f` when `x - f` is less than half of `U(1)`, `c` when it is more, and on a tie (`x - f` exactly half) `c` for a positive `x` and `f` for a negative `x` (ties away from zero).

2. For every unit value `u` of a coarser unit `C` and every finer unit `F` in the same family where converting `u` to `F` does not overflow (finer under D-U4: `F`'s scale divides `C`'s and they differ), implicitly converting `u` to `F` and calling `.floor<C>()`, `.ceiling<C>()` or `.rounded<C>()` always equals `u` (R7, R8).

## Counterexample looks like
Any of the following.

1. `let x = 1500ms`, `let y = -1500ms`, `let z = 1400ms`:

```bayan
x.rounded<Seconds>() == 2s    // tie, positive: away from zero
y.rounded<Seconds>() == -2s   // tie, negative: away from zero
z.rounded<Seconds>() == 1s
```

a generated signed or unsigned value (negatives, ties and whole multiples included) where `f` or `c` is not the nearest bound, the bracket is wider than `U(1)`, or `r` is not the value the tie rule names, for example a `rounded` that always returns `floor` (`1500ms` giving `1s`).

2. `unit Grams(g): i64` and `unit Kilograms(kg) = 1000 g`:

```bayan
let u = 2kg
let f: Grams = u                    // 2000g, implicit finer conversion
f.floor<Kilograms>() == u           // must be true; a false one is the counterexample
```

also with `.ceiling<Kilograms>()` and `.rounded<Kilograms>()`, and with the `core` time families (`2s` through `Milliseconds` and back): one of the three methods returning a value other than `u` is the counterexample.

## Proof notes
Gap (merge of dev's revision draft, 2026-12-02): the proof below was written for the earlier text (ordering and bracket width); it does not yet check that `f`/`c` are the nearest bounds or the tie rule for `r`. Extending it is in work/todo.md.
The case loops over all 15 finer-to-coarser pairs of the `core` time units and a signed factor-3 pair (`Ticks`/`Trios`) with 1514 values each: every value in -300..=300, `k * factor` plus 0, ±1, ±half and ±half±1 for k in -50..=50 (the ties for even factors), and i64 max, max - 1, min and min + 1; and over four unsigned pairs (`Packets` to `Dozens (12 pk)`, to `Grosses (12 dz)`, `Dozens` to `Grosses`, `Packets` to `Bundles (7 pk)`) with 1307 values each: 0..=600, `k * factor` plus 0, ±1, +half, +half+1, -half, -half-1 for k in 0..=100, and u64 max and max - 1. Each value checks `floor <= rounded <= ceiling` and `ceiling - floor` equal to `U(0)` or `U(1)`.
Mutation: in src/semantics/calls2.byn after `m.returns = target` (line 737) a `.unitFloor` member was bound as `.unitCeiling`; run/l054-rounding-bracket failed at expected line 1, `ns->us: 1514 values, 0 failed`, actual `L054 ns->us fails at 1`.
Restored by copying the saved original back and rebuilding.

## Revision (draft, 2026-12-01)
Proposed by Neon (2026-11-29 review), drafted for the owner; not enacted. The earlier text held `floor <= rounded <= ceiling`, which an implementation returning `floor` for `rounded` satisfies, so ties away from zero went unproven; this text pins `rounded` exactly. The compile-time rejection of a `U` outside `x`'s family (BYN2244) is a guard, not a property, and is dropped from this law; its `diag/` case covers it.
