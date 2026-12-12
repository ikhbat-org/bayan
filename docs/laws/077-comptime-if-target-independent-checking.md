---
id: L077
title: The diagnostics of a program do not depend on its build target
status: proposed
release: unscheduled
sources: spec 031 L2, R5
kind: property
scope: src/semantics/comptime.byn, src/semantics/binder2.byn, src/parser/comptime.byn
---

## Statement
For every program `P`, the diagnostics of checking `P` with `--target t` are the same for every Bayān target `t` (BYN2906 aside, which depends on the build machine only without `--target`).

## Counterexample looks like
A program with a type error inside the Windows branch of a `comptime if`, which `bayan build --target linux-x64` accepts while `bayan build --target windows-x64` reports it; or a call to a function declared only for macOS that is reported for one target and not for another.
