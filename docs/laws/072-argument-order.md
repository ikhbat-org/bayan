---
id: L072
title: Arguments take effect left to right
status: enacted
enacted: 2026-12-05
release: unscheduled
sources: decision 019 §1 (docs/decisions/2026-12-05-019-arg-order-law-and-loop-narrowing.md), spec §9.4 rule 9
kind: guard
scope: src/semantics/region2.byn (`callBorrow`, `argLaterChanges`, `argConflicts`, `argPath`), src/semantics/region.byn (`builtinBorrow`)
proof: tests/cases/run/l072-effects.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'run/l072-' && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'diag/l072-'
---

## Statement
For every call, the effects of its arguments happen in source order, left to right; a method receiver `this` counts as the first argument. An argument passed by value whose type is not a `plainValue` (`src/emitter/lower.byn`: `string`, `List`, `Map`, `StrBuf`, their optionals, structs holding one) may not be followed by an argument of the same call that changes the same path, a prefix of it or a path extending it (an assignment, `take()`, `move`, a `ref`/`out` argument, a `ref this`/`move this` method): BYN3004. An argument passed by `ref` conflicts only when a later argument changes a strict prefix whose storage can move (a list or map element, an optional payload, a resizable container) or switches a union/optional variant or rebinds a handle on that prefix: BYN3004. `f(ref c, by: g(ref c))` stays legal. Two overlapping `ref` arguments in one call are BYN3005.

## Counterexample looks like
`greet(guest, by: rename(ref guest))` compiling and printing `Bilal 1`, or `show(xs, by: xs.take())` printing `true false`; or `pair(tick("first", by: 1), by: tick("second", by: 2))` printing `second` before `first`.

## Proof notes
Run cases: `run/l072-effects` (two effectful arguments in both orders: `first`, `second`, `1 2`, then `second`, `first`, `2 1`), `run/l072-read-before-take` (`false false`, `3 3`), `run/l072-change-then-read` (`Bilal 1`, `false true`), `run/l072-ref-same-path` (`f(ref c, by: g(ref c))` and `f(ref c.x, by: g(ref c))` legal: `4`, `5`). Diag cases: `diag/l072-value-ref` (BYN3004 on a by-value argument and a receiver), `diag/l072-value-prefix` (path extending and prefix), `diag/l072-value-take`, `diag/l072-value-move-this` (a `move this` method as the later argument, after a field, a whole argument and a receiver), `diag/l072-value-builtin` (`m.contains(pick(ref m))`: a builtin's receiver is its first argument), `diag/l072-ref-element` (`bump(ref xs[0], by: grow(ref xs))`), `diag/l072-ref-payload` (`bump(ref o.payment, by: o.ship(42))`, a typestate variant switch; no legal program lends a `ref` to a payload, so BYN2106 is reported beside it, work/todo.md), `diag/l072-ref-handle` (`bump(ref s[0], by: aim(ref s, to: …))`, a span rebound), `diag/l072-ref-overlap` (BYN3005, the existing check, pinned; 0.4.3 already reports it). `xs.append(xs.take().length)` stays legal: `append` lends its receiver by `ref`, and a later change of that same path is rule (c)'s `f(ref c, by: g(ref c))`. An assignment cannot sit in an argument before the call runs: the only block expression there is a `catch` block, which must not complete normally on a call with a value (§8, BYN2611). Break: dropping the plain-value test in `callBorrow` (`continue if !byRef`) fails `diag/l072-value-move-this`, `-prefix`, `-ref` and `-take`; dropping the `move this` change in `callBorrow` fails `diag/l072-value-move-this`; dropping the builtin check in `builtinBorrow` fails `diag/l072-value-builtin`; treating `ref` arguments like value ones (`return true if !byRef` to `return true` in `argConflicts`) fails `run/l072-ref-same-path`; dropping the element, payload or handle trigger in `argConflicts` fails `diag/l072-ref-element`, `diag/l072-ref-payload` or `diag/l072-ref-handle`; skipping the BYN3005 report fails `diag/l072-ref-overlap`; each fails only its own case, all undone.
