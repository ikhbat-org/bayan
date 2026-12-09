# Handoff to a cloud session (ccc): spec 027 phase 2 wave 2, `Io.Evented` sizes, lock/`Arc`/`Atomic` types, sendable
Status: open
Release: unscheduled (phase 2, merges after 0.5.0 ships)
Sources: docs/specs/027-concurrency/027-tasks.md (sections "Phase 2" from T218 and "Sendable and shareable (plan P10,
P11)"), docs/specs/027-concurrency/027-plan.md (*Phase 2 — Approved*: Decisions P9–P11, *Data / interfaces (phase 2)*,
*Testing (phase 2)*)

Written 2026-12-08 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/027-p2-w2-types-ccc`, cut from `feat/027-effects` with phase 1 complete and the phase 2 plan approved by the owner
(T142). Read `AGENTS.md` first, then this file, then `027-spec.md` (R14, R16, R18, R18b), the plan's *Phase 2 —
Approved* section whole, and `docs/memory-leaks.md`.

The main session cannot see your screen. It only reads what you push to this branch. Push early and often.

## Gate and parallel waves

The owner decided on 2026-12-08 to cut 0.5.0 after phase 1 and run phase 2 on ccc now. This branch merges into
`feat/027-effects` only after 0.5.0 has shipped; do not tick T200. Two other sessions run at the same time:

- wave 1, `feat/027-p2-w1-workers-ccc`: runtime C only (`runtime/`, `src/driver/runtime.byn` regen). Do not edit
  `runtime/`.
- wave 3, `feat/027-p2-w3-docs-ccc`: `docs/bayan-spec.md`, `docs/revisions/`, `docs/bayan-concurrency.md`,
  `docs/bayan-library-tiers.md`, `docs/memory-leaks.md`. Do not edit those files.

The phase 2 codes are already reserved (T201, on this branch): BYN6017 NotSendable, BYN6018 NotShareable, BYN6019
SendableContractBroken, BYN6020 GuardAcrossSuspend, BYN6021 ThreadLocalBorrowAcrossSuspend, BYN6022
AtomicTypeNotSupported, BYN6023 ModuleVarNotSynchronized, BYN6024 ComputeRefArgument. When a code gets its
descriptor in `src/semantics/codes.byn`, delete its `plan` line in `docs/diagnostics-allocated.txt` (that file's header
says so) and run `bash scripts/docs/gen-diagnostics.sh --write`. Each new code gets its `docs/diagnostics/` page here.

## Tasks, in order

Read each task line in 027-tasks.md whole; it is the acceptance. Line numbers in task lines are from commit 213dd77be6;
find each symbol by name.

1. T218 `Io.Evented` arguments, T219 BYN6011 for a constant below 1, T294 re-record BYN6013's cases, T277 retire
   BYN6013's page.
2. T220 manifest `workers:` block, T269 manifest cases.
3. T241 lock types, T249 `Arc<T>`, T250 `Atomic<T>`, T287 `AtomicTypeNotSupported` with T288.
4. T279 `AsyncMutex.lock` suspends, plus the built-in test blocks.
5. T224 derivation with T278, then T270 relocation shapes.
6. T225 channel items ask the derivation, with T280 and T231; then T226 retires the BYN3217 and BYN3221 pages.
7. T227 `@sendable` with T283, T228 `@sendable because`, T229 audit bypass list, T230 `bayan audit --sendable`.

Not yours: T221, T266, T222 (sizes reaching the runtime need wave 1's workers), the `.compute`, lock-runtime,
`@threadLocal`, module-storage and watchdog sections, and every `run/` case that needs more than one worker. In T228,
the C-handle case stays `.pending` until spec 023 #17, as the task line says.

## Rules

- The plan's Decisions are the source. Port, do not invent; no fallback for an unported sibling.
- With `Io.Evented(workers: 1)`, every existing `run/` case keeps its output. Diagnostics change only where a task line
  says they do (BYN6013, BYN3217, BYN3221).
- Build the compiler with `bash scripts/bootstrap-build.sh` and use its stage 1 as `BAYAN_EXE`. Run only the selectors a
  task touches: `bayan test tests/cases --only '<kind>/<class>/'`, `bayan test --package src src/semantics --only ...`.
  Do not regenerate `bootstrap/bayan.c`; the main session does that when it merges.
- Expected files come from running with `BAYAN_UPDATE=1`, never typed by hand. Read each recorded `.diag` against the
  plan before committing it.
- Source and tests in separate commits. Every new diagnostic has a `diag/` case and a page.
- Break-test each new check: break it, watch its case fail, `git checkout --` the file, and say which case failed.
- The `in` parameter modifier is redundant (spec §10): leave it out of new code.
- Tick each task in 027-tasks.md as it lands. Push only this branch; do not merge, rebase onto other branches, or
  force-push.

## Status

Status line (edit in place, newest state only): not started.

For each task: the commits (source, tests), what the new cases check, the break you made and the case that failed, and
the runs (selectors, counts). Say what was not run.

## Questions

Spec gaps and design choices you had to make go here, each with the option you implemented (the most conservative
one) and the alternatives. Number them P2W2-1, P2W2-2, ….
