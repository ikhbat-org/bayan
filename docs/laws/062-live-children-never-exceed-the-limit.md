---
id: L062
title: Live children never exceed the limit
status: enacted
enacted: 2026-12-07
release: unscheduled
sources: spec 027 R4
kind: invariant
scope: runtime/bayan-rt.c (byn_scope_spawn), src/emitter/lowerstmt.byn
---

## Statement
For every `scope(limit: n)` with `n >= 1`, at most `n` children spawned directly by that scope are alive (spawned and not yet exited, running or parked) at any instant.

## Counterexample looks like
A limit of four over a thousand spawns, each child printing the live-child count on entry:

```bayan
scope(limit: 4) {
    for i in 0..1000 {
        spawn handle(i)
    }
}
```

A run in which a fifth `handle` runs before any of the four it overlapped has ended is the counterexample.
