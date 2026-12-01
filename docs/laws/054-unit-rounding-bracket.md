---
id: L054
title: Rounding bracket
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 028 R8
kind: property
scope: src/semantics/calls2.byn, src/emitter/cprint/expr.byn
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
