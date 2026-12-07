---
id: L059
title: No child outlives its scope
status: enacted
enacted: 2026-12-07
release: unscheduled
sources: spec 027 R2
kind: invariant
scope: runtime/bayan-rt.c (byn_scope_open, byn_scope_spawn, byn_scope_exit)
---

## Statement
For every program run and every `scope` block, every fiber `spawn`ed in that block has ended by the time the block exits by any non-panicking path: reaching its end, `return`, `break`, `continue`, `try` unwinding out of it, a child failure, a `timeout:`/`until:` deadline, or a cancel of the scope. Leaving early cancels the unfinished children and waits for all of them before the block exits (R2).

## Counterexample looks like
One child still running when its scope exits:

```bayan
void parent(bool early) uses suspend {
    scope {
        spawn child()   // sleeps for 60s, then prints "child done"
        return if early
    }
}

parent(true)
print("parent returned")
```

A run that prints `parent returned` while `child` is still alive is the counterexample.
