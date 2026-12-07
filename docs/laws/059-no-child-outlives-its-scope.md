---
id: L059
title: No child outlives its scope
status: enacted
enacted: 2026-12-07
release: unscheduled
sources: spec 027 R2
kind: invariant
scope: runtime/bayan-rt.c (byn_scope_open, byn_scope_spawn, byn_scope_exit)
proof: runtime/tests/fiber-l059.c
check: mkdir -p tmp && ${CC:-cc} -std=c11 -fwrapv -ffp-contract=off -w -O0 -DBYN_DEBUG -I runtime runtime/tests/fiber-l059.c runtime/bayan-rt.c -o tmp/l059 -lm -ldl && tmp/l059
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

## Proof notes
`runtime/tests/fiber-l059.c` (also run by `runtime/tests/run.sh`) runs 400 seeds of random scope trees on a fake clock, about 3,400 scopes and 6,300 children. Each scope picks one exit form: normal end; `return`, `break`, `continue`, `try` (an early `byn_scope_exit`); a child failure; `timeout:` and `until:` deadlines; and a cancel through an attached cell that a child cancels. Its body sleeps, yields, and leaves early when its own wait is canceled, with a random `limit:` of 0–3. Children sleep, yield, fail now and then, and open scopes of their own up to depth 3, so an outer cancel or failure crosses inner scopes. After each `byn_scope_exit` the driver checks that every spawned child has returned from its body, `live == 0`, and the child list is empty. It fails when an exit form never ran with a child or when nesting never reached depth 2. The per-form counts go to stderr. The run/ cases for each exit form already existed: `scope-return-cancels`, `scope-break-continue-try` (break, continue, try), `scope-first-failure`, `scope-timeout`, `scope-until`, `cancel-source-two-scopes`, and `scope-limit` (normal end).
Mutation: in runtime/bayan-rt.c:7214 (`byn_scope_exit`) `while (s->live > 0) byn_scope_park(s);` became `while (s->live > 0 && !early) byn_scope_park(s);`. The check failed at seed 1: `L059 violated: seed 1, form until, depth 0: spawned 1, ended 0, live 1` (the deadline canceled the body, which then left early), followed by violations for normal, cancel and break at nested depths, and then `panic: switch to a finished fiber` (exit 134). Restored with `git checkout -- runtime/bayan-rt.c`.
