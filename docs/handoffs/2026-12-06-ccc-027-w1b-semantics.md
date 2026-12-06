# Handoff to a cloud session (ccc): spec 027 wave 1 B, semantics (T42, T102, T161, T50, T52, T90, T91, T159, T160, T96)
Status: open
Release: 0.5.0
Sources: docs/specs/027-concurrency/027-tasks.md, docs/handoffs/2026-12-04-ccc-027-t40-emitter.md (*Questions* 1, 2, 15)

Written 2026-12-06 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/027-w1b-semantics-ccc`, cut from `feat/027-effects` at the commit that adds this file. Two other cloud sessions
work at the same time on `feat/027-w1a-scope-ccc` and `feat/027-w1c-runtime-ccc`; the file lists below keep the three
apart. Read `AGENTS.md` first, then this file, then `docs/specs/027-concurrency/027-spec.md` (R1–R3, R6, R6b, R8, R8b,
R9, R12, R12b, R14) and `027-plan.md` (*Semantics*), then Questions 1, 2 and 15 of the T40 handoff above: they say what
`region2.byn` needs for T50.

The main session cannot see your screen. It only reads what you push to this branch. Push early and often.

## Outcome wanted

The concurrency checks the spec names are live in the checker: effects on every suspending and process operation
(T42), the `workers:` rule (T102), the `defer failing (e)` note (T161), `Task<T>` escape and the concurrency help line
on borrows (T50, T52), borrowed items in channels (T90, T91), `CancelSource` copies (T159), `spawn { … }` (T160) and
`provide io:` (T96). Each task ticked in `027-tasks.md` with its `diag/` case, an explain page where the task names
one, or written up under *Questions* with the conservative option taken.

## Protocol

1. **First push within 15 minutes:** a `docs: ccc started` commit touching *Status* below; `git push origin feat/027-w1b-semantics-ccc`.
2. **After each task:** commit, update *Status* (one line per task: done/blocked, the selectors run and their counts,
   the break test), push.
3. **Blocked or a spec gap:** write it under *Questions* (the most conservative option you took meanwhile), push, go on
   with the next task. Nobody is watching live. Do not invent behaviour the spec does not state.
4. **Finished:** last line of *Status* is `DONE <short sha>`; push. The main session reviews and lands the branch.
   No PR, no merge, no other branch.
5. Follow-up messages from the main session may arrive in this conversation; treat them as instructions from the same
   owner-run session that wrote this file.

## Rules

- Commits: Conventional prefixes, no AI attribution lines, no `Co-Authored-By`.
- **Source and expected files in separate commits.** Expected files come from `BAYAN_UPDATE=1`, never typed; the
  expected-file commit message names its cause (the source commit sha or the T-id). The cloud clone has no global
  hooks: install `scripts/ci/pre-commit.sh` as `.git/hooks/pre-commit` (a two-line wrapper that `cd`s to the top of
  the work tree and runs it). It refuses a mixed commit and stages the `tests/cases/FREEZE.tsv` rows itself; check
  with `bash scripts/ci/freeze-check.sh` before each push. Read every regenerated expected file before committing it.
- No `in` parameter modifier in new code (spec §10).
- New diagnostic codes: next free in the range the task names (1xxx parser, 2xxx/3xxx semantics, 6xxx effects); each
  gets a `diag/` case and a page under `docs/diagnostics/` through the usual generator.
- **Scope (yours):** `src/semantics/effects.byn`, `region2.byn`, `binder3.byn`, `codes.byn`, `conversions.byn`,
  `src/parser/exprs.byn`, `src/parser/codes.byn`, `docs/diagnostics/**`, new `tests/cases/diag/` cases the tasks
  name, the ticks in `027-tasks.md`, one entry in `docs/bayan-progress-log.md`.
- **Held by the other two sessions, do not edit:** `src/emitter/**`, `src/semantics/binder2.byn`, `ctx.byn` (A);
  `src/semantics/builtins.byn`, `types.byn`, `runtime/**`, `lib/std/**`, `src/driver/**` (C). Need a change there?
  Write it under *Questions* and stop at that task (for `ctx.byn`, say the field you need: A adds a scope-options
  record there and the main session merges both).
- Never force-push, delete a branch, or push to `dev`/`main`. Main thread only: no subagents.

## How to build and test

1. `bash scripts/bootstrap-build.sh --out tmp/ccc` (~2.5 min) builds `tmp/ccc/bayan-stage1`; rebuild after each
   compiler change. `export BAYAN_EXE=$PWD/tmp/ccc/bayan-stage1` before `test` (the selector refuses without it).
2. Selectors per task: `tmp/ccc/bayan-stage1 test tests/cases --only 'diag/<case>'`; before each push all of `diag/`
   (count = the FREEZE `cases diag` row), `typed/`, `run/`, then `tmp/ccc/bayan-stage1 test --package src src/semantics`
   and `... src/parser`. A new error must not fire on any existing `run/` case or on `lib/std` (`run/` all green shows it).
3. Break test once per task: break the behaviour, see its case fail, `git checkout -- <file>`; record it in *Status*.
4. Full suites, Windows and mutation run on the main session's hosts; say in *Status* what you did not run.

## Tasks (read each line in `027-tasks.md`; order below)

1. **T42** effects. Parts may already be in `effects.byn` (`diag/effect-start-undeclared` exists from the L15 rework):
   check each item of the task line against the code, finish the missing ones, tick it. **T102** BYN6013 (the
   run-time trap half waits for the emitter: say so in *Status*, do not touch `src/emitter`). **T161** the note.
2. **T50** read-only borrows, nested locals and `Task<T>` escape in `region2.byn` (Question 1 (a) of the T40 handoff
   gives the shape; (b), ending spawn borrows at `join()`, belongs here too when it needs only `region2.byn`).
   **T52** `diag/task-returned-from-scope`.
3. **T90** BYN3217 live, **T91** its message and page (lands with T90).
4. **T159** `CancelSource` copy, BYN2780.
5. **T160** `spawn { … }` teaching diagnostic with its fix-it (the same-line operand rule stays).
6. **T96** `provide io:`.

## Status

- 2026-12-06: ccc started.

## Questions
