# Handoff to a cloud session (ccc): spec 029, the diff on a failed `==` (T15a, T15b, T15c, T16, T17, T18)
Status: open
Release: unscheduled (merges into `dev` after 0.5.0 ships)
Sources: docs/specs/029-parallel-tests-assert-diff/029-tasks.md (section "Diff"), 029-spec.md (R11–R18 and
*Spec changes*), 029-plan.md (*Changes by area*, the **Diff (R11–R18)** item, *Data / interfaces*, *Decisions*)

Written 2026-12-09 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/029-assert-diff-ccc`, cut from `dev`. Read `AGENTS.md` first, then this file, then the three sources above
whole.

The main session cannot see your screen. It only reads what you push to this branch. Push early and often.

## Gate and parallel sessions

The owner decided on 2026-12-09 to run more work on ccc while 0.5.0 is cut. This branch merges into `dev` only after
0.5.0 has shipped. Other sessions run at the same time: spec 027 phase 2 waves 1–3 (`runtime/` worker threads,
`src/semantics/`, docs) and spec 029's interrupt work (`feat/029-interrupt-ccc`: signal forwarding in
`runtime/bayan-rt.c`'s spawn path, `src/driver/test.byn`, `golden.byn`, `mutate.byn`). Stay out of the spawn path and
the driver runners; put `byn_assert_diff` and its helpers in one new block of `runtime/bayan-rt.c` so the merge is
mechanical.

A first attempt at the runtime diff exists as commit a65c39b31 (by a wp1 coder, 2026-12-04; pushed as branch `feat/029-t15-wp1`, read it with `git fetch origin feat/029-t15-wp1`). Read it;
reuse what matches the plan, and say in *Status* what you took.

## Tasks, in order

Read each task line in 029-tasks.md whole; it is the acceptance.

1. T15a `byn_assert_diff`: bounded Myers line diff, header, 40-line cap with an exact N; `runtime/tests/assert-diff.c`.
2. T15b escapes, caret by display column, right-to-left fallback.
3. T15c head/tail cut over 128 KiB, bounded cost, the "omitted middle" note.
4. T16 printing each side to a heap string and the call; heap-sized panic message (`cprint/func.byn:713`).
5. T17 lowering: R11 at compile time, source labels, no diff call when R11 does not hold.
6. T18 end-to-end `run/` cases for T15b and T15c.

## Rules

- Port the plan; do not invent. Where the spec or plan is silent, take the most conservative reading and record it
  under *Questions*.
- Source and expected outputs never share a commit: compiler/runtime change in one commit, new or re-recorded
  `tests/cases/` files in the next. Expected lines come from running the built compiler, never typed by hand.
- After a `runtime/` change, regenerate `src/driver/runtime.byn` (`scripts/selfhost/gen-driver-files.sh`) in its own
  commit. Regenerate `bootstrap/` (bayan.c, bayan-rt.c, bayan-rt.h) in its own `chore(bootstrap): regenerate
  bayan.c` commit only when the next task needs it to build (T16 needs T15a's runtime in the compiler that builds
  the tests); the main session regenerates it again at merge.
- Runtime C tests run under ASan (`runtime/tests/` harness, as the existing tests do). T15c's 64 MiB RSS bound is
  measured, not assumed: write the number into *Status*.
- Run the tests each task touches: `runtime/tests`, the new `run/` cases (`bayan test tests/cases --only 'run/<name>'`),
  `emit/` and `src/emitter` blocks after T16/T17. The full suite runs on wp1 at merge, not here.
- Examples and case programs follow the house style: type-first declarations, no `fn`; names like Aisha and Bilal;
  "Salam, world!". Never explain Bayān by comparison to C#.
- Tick each task in 029-tasks.md as it lands. Push only this branch; do not merge, rebase onto other branches, or
  force-push.

## Status

Status line (edit in place, newest state only): not started.

For each task: the commit(s), the tests run and their counts, and any measured number (T15c RSS, T18 case time).

## Questions

Spec gaps and choices you had to make go here, each with the option you took (the most conservative one) and the
alternatives. Number them D029-1, D029-2, ….
