---
id: L053
title: Finer-then-coarser round-trip
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 028 R7, R8
kind: property
scope: src/semantics/conversions.byn, src/emitter/cprint/builtin.byn, src/emitter/cprint/expr.byn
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
