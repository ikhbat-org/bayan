---
id: L080
title: bayan cc and bayan build use the same C compiler and flags
status: proposed
release: unscheduled
sources: spec 034 L-a, R3, R7
kind: property
scope: src/driver/cc.byn, src/driver/cache.byn
proof: src/driver/bounds.byn
---

## Statement
For every target name `t`, mode `m` and CPU `c` that `bayan build` accepts together, `bayan cc --target t --mode m --cpu c` starts the C compiler that `bayan build --target t --mode m --cpu c` starts, with the same flags before the source files, or both refuse with BYN4004.

## Counterexample looks like
`bayan build --target linux-x64 --mode fast` running `zig cc -target x86_64-linux-musl … -O2 -DBYN_NDEBUG` while `bayan cc` with the same options leaves out `-DBYN_NDEBUG` or picks `/usr/bin/cc`.

## Proof notes
Two tests hold it. `src/driver/bounds.byn` runs both commands with a stub `zig` that logs its arguments, over every target and mode, and compares the flags. `src/driver/cc.byn` compares the argument lists over every target, mode and CPU, for `zig cc` and for a system compiler.
