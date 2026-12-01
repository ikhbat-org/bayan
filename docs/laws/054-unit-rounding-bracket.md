---
id: L054
title: Rounding bracket
status: proposed
release: unscheduled
sources: spec 028 R8
kind: property
scope: src/semantics/calls2.byn, src/emitter/cprint/expr.byn
---

## Statement
For every unit value `x` and every coarser unit `U` in its family, with `f = x.floor<U>()`, `c = x.ceiling<U>()` and `r = x.rounded<U>()`, and `k` the factor between `U` and `x`'s unit: `f` is the greatest `U` value not above `x`, `c` the least `U` value not below `x`, so `c - f` is `U(0)` when `x` is a whole multiple of `k` and `U(1)` otherwise; and `r` is `f` when `x - f` is less than half of `U(1)`, `c` when it is more, and on a tie (`x - f` exactly half) `c` for a positive `x` and `f` for a negative `x` (ties away from zero).

## Counterexample looks like
`let x = 1500ms`, `let y = -1500ms`, `let z = 1400ms`:

```bayan
x.rounded<Seconds>() == 2s    // tie, positive: away from zero
y.rounded<Seconds>() == -2s   // tie, negative: away from zero
z.rounded<Seconds>() == 1s
```

a generated signed or unsigned value (negatives, ties and whole multiples included) where `f` or `c` is not the nearest bound, the bracket is wider than `U(1)`, or `r` is not the value the tie rule names, for example a `rounded` that always returns `floor` (`1500ms` giving `1s`).

## Revision (draft, 2026-12-01)
Proposed by Neon (2026-11-29 review), drafted for the owner; not enacted. The earlier text held `floor <= rounded <= ceiling`, which an implementation returning `floor` for `rounded` satisfies, so ties away from zero went unproven; this text pins `rounded` exactly. The compile-time rejection of a `U` outside `x`'s family (BYN2244) is a guard, not a property, and is dropped from this law; its `diag/` case covers it.
