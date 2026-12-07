---
id: L060
title: Cancellation is caught only by its own scope
status: enacted
enacted: 2026-12-07
release: unscheduled
sources: spec 027 R6, R6b
kind: property
scope: runtime/bayan-rt.c (byn_fiber_cancel, byn_scope_exit)
proof: tests/cases/run/l060-catch-forms.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'run/l060-'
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

## Proof notes
Two run cases. `run/l060-catch-forms`: under `scope(cancel: src)`, six children and the body each park in a call that can fail, one catch form each: a `catch { }` block on a channel send parked on a full buffer (the counterexample's shape), a `catch { }` block on a failing sleep, `catch 42`, `catch switch { ReadError e => … }`, `catch return` (its caller would print had it returned), and `catch (ReadError.empty) 7`; the body uses `catch 0`. A sibling cancels the source. Every `defer` prints, no "must not print" line prints, and control continues after the block (`after scope: canceled true`). `run/l060-nested-scopes`: each round nests a child's inner scope inside the canceled one. A plain inner scope and an inner `scope(cancel:)` whose source is not canceled, under an outer source cancel: the leaf under the inner scope unwinds before the middle fiber's `defer`, and nothing after the inner block or after a `catch` around the call that holds it prints. Both sources canceled by one fiber, inner first, with no suspend point between: the unwind still ends at the outer boundary. Only the inner source canceled: the code after the inner block runs and the outer scope ends normally. The enclosing scope canceled by a sibling's failure fails with it, and one canceled by `timeout:` fails with `DeadlineError.exceeded`. The `.stdout` files were written by `BAYAN_UPDATE=1`.
Mutation (in scope): in `byn_scope_exit` (runtime/bayan-rt.c:7218, and its copy in src/driver/runtime.byn:8269, which the compiler embeds), `if (f->cancel && !byn_scope_cancel_is_mine(s)) return BYN_STATUS_CANCELED;` became `if (f->cancel && false) return BYN_STATUS_CANCELED;`, so an inner scope catches an outer cancel. The compiler was rebuilt with it. `run/l060-nested-scopes` failed at expected line 3, `plain middle: unwound`, actual `plain: after inner, must not print`. `run/l060-catch-forms` still passed: it has no inner scope, and its cancel targets its own scope. Restored with `git checkout -- src/driver/runtime.byn` (runtime/bayan-rt.c too).
Mutation (catch forms): in src/emitter/lowerexpr.byn:1454 the cancel point after a failing call (`t55AfterCall(...)`, just before `catch` reads the error) was commented out and the compiler rebuilt. Both cases failed: catch-forms at expected line 2, `body: unwound`, actual `body: caught 0, must not print`; nested-scopes (before FIX1's `both` round change) at expected line 2, `plain leaf: unwound`, actual `plain outer body: caught 0, must not print`. Restored with `git checkout -- src/emitter/lowerexpr.byn`.
