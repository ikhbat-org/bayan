---
id: L078
title: Erasing a comptime if to its taken branch keeps the build
status: proposed
release: unscheduled
sources: spec 031 L3, R9, R11
kind: property
scope: src/emitter/lower.byn, src/semantics/compile.byn
---

## Statement
For every program `P` and target `t`, replacing each `comptime if` chain by the body of its branch for `t` (or by nothing when no branch is taken) yields a program whose emitted C and link flags for `t` are identical to `P`'s. A redundant `os:` (BYN2907) names the OS of every target its branch is taken on, so it still links on `t` after erasure.

## Counterexample looks like
A program whose C for `--target macos-arm64` differs from the C of the same program with its chain replaced by the macOS branch's declarations: a function renamed, a prototype or `@link` line missing or added, a test counted differently.
