---
id: L051
title: Unit erasure
status: proposed
release: unscheduled
sources: spec 028 R1, R7, R8, R9, R10
kind: property
scope: src/emitter/cprint/common.byn, src/emitter/cprint/builtin.byn
---

## Statement
For every program using unit types that passes `bayan check`, and every unit type `U` with storage type `S` in it: (a) the C type emitted for `U` has `sizeof` and `_Alignof` equal to those of `S`'s C type (R1); (b) every `+`, `-`, unary `-`, scalar `*`, same-family `/` and implicit finer conversion on `U` values is emitted as `S`'s checked operation, the conversion being the checked multiply by the exact positive integer factor between the units (R7, R10), never an unchecked C operator on the operands.

## Counterexample looks like
`unit Grams(g): i64` and `unit Kilograms(kg) = 1000 g`:

```bayan
let w = 2kg + 500g
```

The C for `w`'s type has a size or alignment other than `int64_t`'s, or `w` is computed with a plain C `+` or `*` instead of the checked `i64` helper, or the `kg` operand is not multiplied by 1000.

## Revision (draft, 2026-12-01)
Proposed by Neon (2026-11-29 review), drafted for the owner; not enacted. The earlier text ("nothing about a unit survives into the C besides its storage type and these operations") cannot be proven as a negative and overlapped L053, L054 and L056 on arithmetic values. This text narrows the law to the two checkable parts, storage layout and checked-operation emission, and adds R8 and R9 to `sources`. Values of conversions and rounding stay with L053 and L054.
