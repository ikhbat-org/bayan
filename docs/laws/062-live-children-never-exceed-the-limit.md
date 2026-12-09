---
id: L062
title: Live children never exceed the limit
status: enacted
enacted: 2026-12-07
release: unscheduled
sources: spec 027 R4
kind: invariant
scope: runtime/bayan-rt.c (byn_scope_spawn), src/emitter/lowerstmt.byn
proof: runtime/tests/fiber-l062.c
check: mkdir -p tmp && ${CC:-cc} -std=c11 -fwrapv -ffp-contract=off -w -O0 -DBYN_DEBUG -I runtime runtime/tests/fiber-l062.c runtime/bayan-rt.c -o tmp/l062 -lm -ldl && tmp/l062 && bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'run/scope-limit'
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

## Proof notes
`runtime/tests/fiber-l062.c` (also run by `runtime/tests/run.sh`) runs 300 seeds on a fake clock for each of `limit:` 1, 2, 3, 5 and 8, about 22,600 spawns in all. The owner spawns bare children and tasks (default and collect policy, some joined at once), sleeping or yielding between spawns. Children sleep, yield, sometimes fail, which cancels the scope and leaves the owner's spawn loop early, and sometimes open a nested scope with its own limit whose children do not count toward the outer one. The driver keeps its own count of the scope's direct children alive, from a spawn returning 0 until the child's body returns, and checks both that count and the runtime's `live` against n at every spawn entry, every spawn return and every child start (about 68,000 checks). It fails when a limit never filled its cap in any run. The per-limit counts go to stderr. The emitter's lowering of `limit:` is covered by the existing `run/scope-limit` (a peak of exactly 4 of 1,000 children under `limit: 4`, and a spawn parked at the cap sees a sibling's cancel) and `run/scope-limit-dynamic-trap`, which the check also runs.
Mutation: in runtime/bayan-rt.c:7142 (`byn_scope_spawn`) `s->live >= s->limit` became `s->live > s->limit`. The driver failed with `L062 violated: seed 1, limit 1, depth 0, spawn return: alive 2, live 2` and `L062 violated 377002 times` (exit 1). Restored with `git checkout -- runtime/bayan-rt.c`.
Latch case (027 T151, owner R5-4): `run/scope-limit-latch` (matched by the `run/scope-limit` selector above) holds 6 children under `limit: 3` on a latch, and a coordinator sees 3 alive and no fourth within 20 ms in each round. With the same `>=`→`>` mutant in `byn_scope_spawn`, the emitted program printed `round 1: 4 alive, over the limit` (12-08, `tmp/t151/break.sh`).
