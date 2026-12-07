---
id: L063
title: Sibling borrows are exclusive
status: enacted
enacted: 2026-12-07
release: unscheduled
sources: spec 027 R2
kind: guard
scope: src/semantics/region2.byn, src/semantics/region.byn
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
