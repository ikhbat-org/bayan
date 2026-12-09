# Handoff to a cloud session (ccc): spec 029, interrupt forwarding (T5, T6, T9)
Status: open
Release: unscheduled (merges into `dev` after 0.5.0 ships)
Sources: docs/specs/029-parallel-tests-assert-diff/029-tasks.md (T5, T6, T9), 029-spec.md (R6), 029-plan.md
(*Changes by area*: **Interrupt forwarding (R6)**, **Worker `sh` in its own group (R6)**, **Windows (R3, R6)**;
*Risks & mitigations*; *Decisions*, including 2026-12-03-016 and 2026-12-03-017)

Written 2026-12-09 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/029-interrupt-ccc`, cut from `dev`. Read `AGENTS.md` first, then this file, then the three sources above whole.

The main session cannot see your screen. It only reads what you push to this branch. Push early and often.

## Gate and parallel sessions

The owner decided on 2026-12-09 to run more work on ccc while 0.5.0 is cut. This branch merges into `dev` only after
0.5.0 has shipped. Other sessions run at the same time: spec 027 phase 2 waves 1–3 (`runtime/` worker threads,
`src/semantics/`, docs) and spec 029's diff work (`feat/029-assert-diff-ccc`: a new `byn_assert_diff` block in
`runtime/bayan-rt.c`, `src/emitter/`). Keep your runtime changes to the spawn/wait path and the new handler, and
stay out of `src/emitter/` except the lowering `Rt.Internal.runGroup` needs.

## Tasks, in order

Read each task line in 029-tasks.md whole; it is the acceptance.

1. T5 group list and forwarding handler, depth clamp, `PR_SET_PDEATHSIG`, the `result-cache` depth hashing; the
   runtime C tests the task lists, on Linux. macOS cannot run here: write the tests so they also build on macOS, and
   say in *Status* that the macOS run is owed (the main session runs it).
2. T6 `Rt.Internal.runGroup` (builtin, runtime, lowering) and its C test and `run/` case. The Windows half (Job
   Object check on wp1) cannot run here: write the Windows test, mark it owed in *Status*, and change no other
   Windows runtime code.
3. T9 interrupt wiring in the test driver, the golden runner and `--mutate`; the R6 acceptance run on Linux.

## Rules

- Port the plan and the decisions; do not invent. Where they are silent, take the most conservative reading and
  record it under *Questions*.
- Source and expected outputs never share a commit: compiler/runtime change in one commit, new or re-recorded
  `tests/cases/` files in the next. Expected lines come from running the built compiler, never typed by hand.
- After a `runtime/` change, regenerate `src/driver/runtime.byn` (`scripts/selfhost/gen-driver-files.sh`) in its own
  commit. T9's driver calls `Rt.Internal.runGroup`, so the compiler that builds the driver must know it: regenerate
  `bootstrap/` (bayan.c, bayan-rt.c, bayan-rt.h) in its own `chore(bootstrap): regenerate bayan.c` commit after T6;
  the main session regenerates it again at merge.
- Timing claims (2 s, the grace per depth) are measured on this VM and written into *Status* with the numbers.
- Run the tests each task touches: `runtime/tests`, the new `run/` case, `src/driver` blocks for `test.byn`,
  `golden.byn`, `mutate.byn`, `scripts/selfhost/result-cache` tests. The full suite runs on wp1 at merge, not here.
- Tick each task in 029-tasks.md as it lands. Push only this branch; do not merge, rebase onto other branches, or
  force-push.

## Status

Status line (edit in place, newest state only): not started.

For each task: the commit(s), the tests run and their counts, measured times, and what is owed on macOS or Windows.

## Questions

Spec gaps and choices you had to make go here, each with the option you took (the most conservative one) and the
alternatives. Number them I029-1, I029-2, ….
