---
id: L051
title: Unit erasure
status: proposed
release: unscheduled
sources: spec 028 R1, R7, R10
kind: property
scope: src/emitter/cprint/common.byn, src/emitter/cprint/builtin.byn
---

## Statement
For every program using unit types that passes `bayan check`, unit types always have the same size, alignment, and runtime arithmetic values as their storage types with explicit scale factors: a unit type is a copyable value with the size and runtime representation of its storage type `S` (R1), and every unit operation emits the `S` arithmetic the scale factors state — an implicit finer conversion is the checked multiply by the exact positive integer factor between the units (R7), `+`, `-`, `==`, `!=`, `<`, `<=`, `>`, `>=`, unary `-`, scalar `*` and same-family `/` are the storage type's checked operations (R10), and `.floor<U>()`, `.ceiling<U>()`, `.rounded<U>()`, `U(raw)` and `S(u)` are pure `S` arithmetic (R8, R9). Erasure happens in `cprint`; nothing about a unit survives into the C besides its storage type and these operations.

## Counterexample looks like
`unit Grams(g): i64` and `unit Kilograms(kg) = 1000 g`:

```bayan
let w = 2kg + 500g
```

The C for `w` names any type but `int64_t`, or the emitted computation gives a value other than `Grams` 2500 (for example the coarser operand dropped instead of multiplied by 1000, or an unchecked `+` where the checked helper belongs).
