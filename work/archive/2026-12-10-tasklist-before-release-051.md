# Tasklist — bayan (archived 2026-12-10)

Archived 2026-12-10, after 0.3.0 through 0.5.0 shipped. It was last edited on 2026-12-03, and from then until
2026-12-10 the live tracking happened only in the session's own task list, not here. Where each open item stands
on 2026-12-10, read from `dev`:
T2 shipped (0.3.0, 2026-11-14). T3 not rechecked; the C# test projects left with spec 019b. T4 written (spec 019:
123 of 124 tasks). T6 is spec 029 (11 of 28 ticked; the parallel pool and diffs are merged). T5, T7, T8, T9 (code),
T10, T11, and the MCP side track carry over to `work/tasklist.md`.

Every task for the body of work currently underway. This file **stays put** while work moves
through it: the `status/` rotation is a three-deep sliding window over this list, not a copy of
it.

The unit is one body of work, not one task and not the whole project. "Migrate the storage layer"
is a tasklist. When that work is done the file is emptied and refilled for the next body of work,
and what shipped is summarised in `CHANGELOG.md`.

## How it feeds the rotation

```
tasklist.md        T1 [x]  T2 [x]  T3 [x]  T4 [ ]  T5 [ ]  T6 [ ]  T7 [ ]
                            |       |       |
                            v       v       v
status/          previous.md  current.md  next.md      <- one task each
```

On each task completion, in this order:
1. `current.md` -> `previous.md`
2. `next.md` -> `current.md`
3. the next unchecked task here -> `next.md`, and tick it off here when it lands

`/status roll` does exactly this. `tasklist.md` is not touched by the rotation except for the
tick.

## Relationship to the neighbours

- `todo.md` is the *unscheduled* backlog: things worth doing that nobody has committed to. A task
  arrives here from there, or from a spec, or from the user directly.
- For Durable-tier work this list is `docs/specs/<NNN>-*/<NNN>-tasks.md`. Point at it rather than
  duplicating it — two copies of a task list is one stale copy.
- `milestones.md` is where the project is going. A tasklist is how one milestone gets done.

## Current work: the 0.3.0 release and its follow-ups (detail: `docs/RELEASING.md`, `docs/bayan-progress-log.md`)

- [x] **T1 — Preflight done, dev ready** — done when: the three-host preflight is fixed and merged into dev (`docs/bayan-progress-log.md`, "0.3.0 release preflight on three hosts")
- [ ] **T2 — Release 0.3.0** — done when: dev is pushed and merged to main, the `0.3.0-rc.1` dry run passes, tag v0.3.0 is published (the user does these)
- [ ] **T3 — Recheck `CliMemoryBoundsTests` on the dry run** — done when: the 25 rows pass on Linux in the release dry run (failed the 2026-11-12 dry run)
- [ ] **T4 — Write spec 019, the .NET exit** — done when: `docs/specs/019-*/` holds spec, plan and tasks (`docs/bayan-milestones.md`, Target: zero dependencies)
- [ ] **T5 — Spec 015 ports T9–T17** — done when: the listed scripts are Bayān tools with parity tests (`docs/specs/015-tooling/015-tasks.md`)

## Queued after spec 020 (owner, 2026-12-02)

Order: 0.4.3 tag (at eed14699f, the 028 close) → 020 (with decision 9, the `tmp/` own-writes rule) → T6 → spec 027 → T7 → T8 → T9 → T10 (float engine). Side tasks between waves: T11 (measurement baseline). Side track, now: plan 021 T4, the MCP server.

- [ ] **T6 — Spec: parallel test blocks plus diffs on a failed `==`** (before spec 027, owner 2026-12-02) — done when: a spec under `docs/specs/` is written and built. `bayan test --jobs` runs test blocks in parallel (it is refused at `src/driver/test.byn:268` today; 113 blocks took 188 s serially). A failed `assert a == b` on strings, lists or structs prints a line diff under the power-assert tree.
- [ ] **T7 — Build the spec'd test features that are not built yet** — done when: each one has a `run/` case and passes: `@cases(constList)`, property tests (`requires`-driven), doctests, `bench`, `fuzz`, model tests, `@pairwise`, `@nightly`. These are all designed in spec §20 already. Order: after spec 027.
- [ ] **T8 — Spec 023, catch-up** — done when: `docs/specs/023-spec-catch-up/023-tasks.md` is written and built (the spec is approved and the plan is drafted; there is no tasks file yet).
- [ ] **T9 — Revision 0024, numeric conversions** — done when: the compiler implements `docs/revisions/0024-numeric-conversions-and-dec.md`, with `diag/` and `run/` cases (the text is applied; no code yet).
- [ ] **T10 — Float engine (Zig PR #37793 / rsc unrounded scaling)** (owner, 2026-12-03: "make sure it gets addressed, now or later") — done when: the handoff's *Done means* holds (`docs/handoffs/2026-12-03-float-engine.md` §8): F1 oracles pass on the new engine, no libc float text on any path, goldens byte-identical, table verified, `docs/float.md` current, draft revisions F-R1–F-R4 written and not applied. Order: after T9; F0 (read-only inventory) may run earlier as a side task between waves. First step: resolve its *Notes on receipt* (no C# oracle since 019b). F0 also records the float baseline (Neon, 2026-12-03): format and parse ns/op, binary size, and the locale the numbers were taken under, checked in under T11's dated baselines.
- [ ] **T11 — Measure-first performance baseline** (owner via Neon, 2026-12-03: keep in the pipeline, do not block current work) — done when: a dated baseline is checked in under `bench/results/` covering 3 macro workloads plus 1 micro suite on four axes (wall time, peak RSS, binary size, allocations), and a run more than 10% worse on any axis fails. Plan: `docs/plans/2026-12-03-025-bench-harness.md`. Extends what exists: `bench/baseline.sh` (build time, rebuild time, binary sizes) and `.github/workflows/bench-nightly.yml` (Bayān/C ratios on hash and parse, 10% gate); new scripts are Bayān under `tools/bench/`. Areas the numbers will rank: build-pipeline split, I/O buffering, non-float text primitives, emitted C quality, allocations, binary size. Order: side task between waves; its numbers pick what to improve, nothing is optimized before them.
- [ ] **Side track — Plan 021 T4, MCP server** — done when: `tools/mcp/` serves `check`, `explain`, `test --only` and `format --check`, plus `format` and `fix` behind `--allow-write`, with the protocol revision pinned in the plan (`docs/plans/2026-11-27-021-tooling.md` T4).
