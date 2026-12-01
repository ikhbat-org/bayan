---
id: L054
title: Rounding bracket
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 028 R8
kind: property
scope: src/semantics/calls2.byn, src/emitter/cprint/expr.byn
proof: tests/cases/run/l054-rounding-bracket.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'run/l054-'
---

## Statement
For every unit value `x` and every coarser target unit `U` in the same family (a target `U` outside `x`'s family is rejected with BYN2244, D-U5), `x.floor<U>() <= x.rounded<U>() <= x.ceiling<U>()` always holds, and `x.ceiling<U>() - x.floor<U>()` always equals `U(0)` or `U(1)`, where `floor` rounds toward negative infinity, `ceiling` toward positive infinity, and `rounded` to nearest with ties away from zero (R8).

## Counterexample looks like
`let x = 1500ms`:

```bayan
x.floor<Seconds>() <= x.rounded<Seconds>()
x.rounded<Seconds>() <= x.ceiling<Seconds>()
x.ceiling<Seconds>() - x.floor<Seconds>() == 1s   // and == 0s for a whole multiple
```

a generated signed or unsigned value (negatives and ties included) where an ordering fails, or where the bracket is wider than `U(1)`, for example `x.ceiling<Seconds>() - x.floor<Seconds>()` equal to `2s`.

## Proof notes
The case loops over all 15 finer-to-coarser pairs of the `core` time units and a signed factor-3 pair (`Ticks`/`Trios`) with 1514 values each: every value in -300..=300, `k * factor` plus 0, ±1, ±half and ±half±1 for k in -50..=50 (the ties for even factors), and i64 max, max - 1, min and min + 1; and over four unsigned pairs (`Packets` to `Dozens (12 pk)`, to `Grosses (12 dz)`, `Dozens` to `Grosses`, `Packets` to `Bundles (7 pk)`) with 1307 values each: 0..=600, `k * factor` plus 0, ±1, +half, +half+1, -half, -half-1 for k in 0..=100, and u64 max and max - 1. Each value checks `floor <= rounded <= ceiling` and `ceiling - floor` equal to `U(0)` or `U(1)`.
Mutation: in src/semantics/calls2.byn after `m.returns = target` (line 737) a `.unitFloor` member was bound as `.unitCeiling`; run/l054-rounding-bracket failed at expected line 1, `ns->us: 1514 values, 0 failed`, actual `L054 ns->us fails at 1`.
Restored by copying the saved original back and rebuilding.
