---
id: L060
title: Cancellation is caught only by its own scope
status: proposed
release: unscheduled
sources: spec 027 R6, R6b
kind: property
scope: runtime/bayan-rt.c (byn_fiber_cancel, byn_scope_exit), src/emitter/lowerexpr.byn (mayCancel)
---

## Statement
For every program and every cancel, no `catch` form stops a cancel unwind: a `catch` on the call that suspended, a `catch switch`, and a `catch` binding a value all pass the cancellation through, and the unwind ends only at the boundary of the scope that was canceled. `scope(cancel: src)` continues after its block; a cancel of an enclosing scope continues outward past an inner scope (R6, R6b).

## Counterexample looks like
A cancel caught as if it were an error value:

```bayan
scope(cancel: src) {
    spawn {
        try {
            Fiber.sleep(for: 10s)
        } catch e {
            print("caught")   // must not print: a cancel is not an error value
        }
        print("continued")    // must not print: the unwind ends only at the scope
    }
    src.cancel()
}
```

A run printing either line is the counterexample.
