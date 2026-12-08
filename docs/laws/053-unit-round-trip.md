---
id: L053
title: Finer-then-coarser round-trip
status: retired
enacted: 2026-12-01
release: unscheduled
sources: spec 028 R7, R8
kind: property
scope: src/semantics/conversions.byn, src/emitter/cprint/builtin.byn, src/emitter/cprint/expr.byn
proof: tests/cases/run/l053-unit-round-trip.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'run/l053-'
---

## Statement
For every unit value `u` of a coarser unit `C` and every finer unit `F` in the same family where converting `u` to `F` does not overflow (finer under D-U4: `F`'s scale divides `C`'s and they differ), implicitly converting `u` to `F` and calling `.floor<C>()`, `.ceiling<C>()` or `.rounded<C>()` always equals `u` (R7, R8).

## Counterexample looks like
`unit Grams(g): i64` and `unit Kilograms(kg) = 1000 g`:

```bayan
let u = 2kg
let f: Grams = u                    // 2000g, implicit finer conversion
f.floor<Kilograms>() == u           // must be true; a false one is the counterexample
```

also with `.ceiling<Kilograms>()` and `.rounded<Kilograms>()`, and with the `core` time families (`2s` through `Milliseconds` and back): one of the three methods returning a value other than `u` is the counterexample.

## Proof notes
The case loops over all 15 coarser-to-finer pairs of the `core` time units (`us`, `ms`, `s`, `min`, `h` to each finer unit) with every raw value in -300..=300 and four values at the pair's overflow edge (`i64 max / factor`, one less, and both negated), 605 per pair, and over the `u64` family `Packets`/`Bundles (7 pk)`/`Crates (3 bd)` (three pairs, 0..=600 and `u64 max / factor` and one less, 603 per pair). Each value is converted with `let f: F = u` and checked with `.floor`, `.ceiling` and `.rounded` back to the coarser unit; the output prints the count and failures per pair.
Mutation: in src/emitter/cprint/builtin.byn:618 the `.toFinerUnit` multiply used `{scale + 1}` for `{scale}`; run/l053-unit-round-trip failed at expected line 1, `us->ns: 605 values, 0 failed`, actual `L053 us->ns fails at -300` (and the overflow-edge rows trapped, adding stderr and an exit code).
Restored by copying the saved original back and rebuilding.

## History
retired 2026-12-07: merged into L054
