---
id: L062
title: Live children never exceed the limit
status: proposed
release: unscheduled
sources: spec 027 R4
kind: invariant
scope: runtime/bayan-rt.c (byn_scope_spawn)
---

## Statement
For every `scope(limit: n)` with a constant `n >= 1`, at most `n` children spawned by that scope are running at any instant: `spawn` parks the parent at the cap, so a counterexample is a run in which `n + 1` children are alive at once (R4).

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
