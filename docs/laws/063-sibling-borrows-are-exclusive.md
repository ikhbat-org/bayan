---
id: L063
title: Sibling borrows are exclusive
status: enacted
enacted: 2026-12-07
release: unscheduled
sources: spec 027 R2
kind: guard
scope: src/semantics/region2.byn, src/semantics/region.byn
proof: tests/cases/diag/l063-sibling-borrows-rejected.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'diag/l063-'
---

## Statement
No accepted program lets two fibers hold a `ref` to one value, or one a `ref` while another reads it: while a child holds a `ref` to a parent local, neither the parent nor a sibling may use that local, and while the child holds a read-only borrow neither may mutate it, until the child's task is joined or the scope ends (R2).

## Counterexample looks like
A parent writes a local while its child holds a `ref` to it:

```bayan
var n = 0
scope {
    spawn bump(ref n)   // bump writes through the ref
    n = 1               // parent uses the same local before join()
}
```

`bayan check` accepting this program, or a sibling using the local the same way, is the counterexample.

## Proof notes
Two cases. `diag/l063-sibling-borrows-rejected` has 22 rows, one function each, and each reports one error at the use: with a child holding `ref`, the parent reads, assigns, compound-assigns, passes by `ref`, passes by value, moves (BYN3006), reads a `ref this` receiver, reads in an inner `scope`, and reads after a `join()` that may be skipped (BYN3220); a sibling reads, takes `ref` (BYN3004), reads the receiver, is spawned by an earlier loop iteration, or is spawned in an inner `scope` (BYN3220). With a child holding a read-only borrow, the parent assigns, compound-assigns, passes by `ref`, appends, or moves, and a sibling takes `ref` to the local or the `ref this` receiver (BYN3004, BYN3006). `diag/l063-sibling-borrows-accepted` expects no diagnostic: siblings and the parent reading together, a read in a loop, distinct locals, and a use after `join()` or after the scope. Both `.diag` files were written by `BAYAN_UPDATE=1`.
Mutation: in src/semantics/region2.byn:2161 `} else if borrow.exclusive {` became `} else if !borrow.exclusive {`. Both cases failed: rejected at expected line 1, `` error BYN3220: `n` is used while the task `bump` holds `ref` to it `` (the actual output started with the r06 BYN3006 instead); accepted at line 1, which reported `` error BYN3220: `n` is used while the task `peek` holds `ref` to it ``. Restored with `git checkout -- src/semantics/region2.byn`.
