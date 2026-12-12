---
id: L079
title: bayan format keeps the C and link flags of every target
status: proposed
release: unscheduled
sources: spec 031 L4, R9, R15
kind: property
scope: src/driver/format.byn, src/driver/layout.byn
---

## Statement
For every program `P` and target `t`, `bayan format P` emits the same C and the same link flags for `t` as `P`, including after it removes a redundant `@link(…, os:)` argument (BYN2907). A disjoint `os:` (BYN2905) is never removed.

## Counterexample looks like
`@link("m", os: .windows)` inside a branch taken only on Linux removed by `bayan format`, so the formatted program links `libm` on Linux where the original linked it nowhere.
