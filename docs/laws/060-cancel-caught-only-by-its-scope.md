---
id: L060
title: Cancellation is caught only by its own scope
status: enacted
enacted: 2026-12-07
release: unscheduled
sources: spec 027 R6, R6b
kind: property
scope: runtime/bayan-rt.c (byn_fiber_cancel, byn_scope_exit)
---

## Statement
For every program and every cancel, no `catch` form stops a cancel unwind: a `catch` on the call that suspended, a `catch switch`, and a `catch` binding a value all pass the cancellation through, and the unwind passes through every nested inner scope (after that inner scope joins its own children) until it reaches the boundary of the outermost canceled scope, where it ends. `scope(cancel: src)` continues after its block; a cancel of an enclosing scope continues outward past an inner scope (R6, R6b).

## Counterexample looks like
A cancel caught as if it were an error value:

```bayan
void sendBlocked(ref Sender<i32> sender) uses suspend, alloc fails ChannelError {
    sender.send(1) catch {
        print("caught")   // must not print: a cancel is not an error value
    }
    print("continued")    // must not print: the unwind ends only at the scope
}

var (sender, receiver) = Channel<i32>.open(capacity: 1)
sender.send(0) catch { panic("the buffer has room") }   // fills the buffer, so the child's send parks
let src = CancelSource()
scope(cancel: src) {
    spawn sendBlocked(ref sender)
    Fiber.yieldNow()          // let the child reach the parked send
    src.cancel()
}
```

A run printing either line is the counterexample.
