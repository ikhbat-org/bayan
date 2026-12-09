# Tasklist — bayan

Every task for the body of work underway. This file stays put: the `status/` trio is a three-deep window over
it, and only the ticks change. `todo.md` is the unscheduled backlog; spec task lists (`docs/specs/<NNN>-*/<NNN>-tasks.md`)
hold the detail and are pointed at, not copied. Previous list: `archive/2026-12-10-tasklist-before-release-051.md`.

## Current work: 0.5.1 and the 0.5.x queue (from 2026-12-10)

Order (owner, 2026-12-08/12-10): publish 0.5.1 → bring back the finished ccc branches → 027 phase 2 → 023 FFI.

- [ ] **T1 — Release 0.5.1** — done when: PR #12 (`chore/release-0.5.1`) is green and merged, v0.5.1 is tagged and published (the owner merges and tags), then installed here with `bayan --version` and `bayan doctor` passing. 0.5.0 was tagged but never published (release run failed); the owner chose 0.5.1 on 2026-12-10, with the L058 reword.
- [ ] **T2 — Dev batch PR #11** — done when: `chore/dev-batch-2026-12-09` is refreshed from `dev` after #12 merges, CI is green once, and the owner merges it.
- [ ] **T3 — Bring back the ccc review results** — done when: the review sessions for 020 T2, 020 T13b, 029 interrupt, 029 assert-diff and 027 P2 w1–w3 have pushed, each branch is read, tested, reviewed (0 HIGH / 0 MEDIUM) and merged, or relaunched if still silent. Session ids: `tmp/ccc1209/review-sessions.txt`. No pushes as of 2026-12-10 afternoon; the callback canary (session_01D8dMhAGCH6SXBygccUiMMA) is silent too. Owner checks a session page before any relaunch.
- [ ] **T4 — Fil-C option (c), fiber thread backend** — done when: `feat/filc-fiber-thread` is merged (owner 2026-12-09: 0.5.1; SIGPIPE option A guarded). Landed on the branch at 028f1ed68f with wp1 golden and runtime passing.
- [ ] **T5 — Fil-C option A, nightly** — done when: goldens run under the Fil-C-built compiler on wp1 (`filc.sh --compiler`, fixed in 9003a4a434) and the result is recorded.
- [ ] **T6 — Spec 027 phase 2** — done when: the phase 2 tasks in `docs/specs/027-concurrency/027-tasks.md` are done (100 open on 2026-12-10).
- [ ] **T7 — Spec 023 #17, C FFI and derive** — done when: `feat/023-ffi` (T4.1–T4.5, T4.7) and `feat/023-derive` are reviewed (code review + Neon review of the C side, owner 2026-12-10) and merged after 0.5.1. FFI: the ccc session pushed nothing in 11 h; since 2026-12-10 it is built locally by worker `ffi-023` in `.worktrees/feat-023-ffi`, run 1 = gap list + T4.1 + T4.2. Lawh's window waits on it (native shim meanwhile). Unblocks 027 T143.
- [ ] **T8 — Stored callbacks, design options** — done when: the ccc doc (`docs/handoffs/2026-12-10-0000-ccc-callback-options.md`, branch `docs/ccc-callback-options`) is back and the owner has picked an option.
- [ ] **T9 — Hover plan 028 T0** — done when: the Linux repeat on wp1 is measured (macOS done, A2-lite by owner rule 1).
- [ ] **T10 — Interleaving fuzz rerun** — done when: cases 0–20 rerun on wp1 on an idle host (triage: the build failures and stdout loss were the disk filling up).

## Waiting on the owner

- [ ] **T11 — BAYAN_CC (#88)** — Neon and Fable both pick option 2 (make the PATH hit absolute); they differ on the doctor test shape (golden vs helper).
- [ ] **T12 — Open asks** — Fil-C (c) target version, M1 Max reference machine, Lawh 003 Q6/Q8 and RI>128, Midad 002/003 questions, std.text normalization.

## Carried over (open specs and earlier queue)

- [ ] **T13 — Spec 029 rest** (17 open) — `docs/specs/029-parallel-tests-assert-diff/029-tasks.md`.
- [ ] **T14 — Spec 020 rest** (4 open; T15 deferred) — `docs/specs/020-test-result-cache/020-tasks.md`.
- [ ] **T15 — Spec 025, LLM eval set** (19 open) — `docs/specs/025-llm-eval-set/025-tasks.md`.
- [ ] **T16 — Spec 015, tooling ports** (2 open) — `docs/specs/015-tooling/015-tasks.md`.
- [ ] **T17 — Spec 030, generators** (1 open) — `docs/specs/030-generators/030-tasks.md`.
- [ ] **T18 — Spec'd test features not built yet** — `@cases(constList)`, property tests, doctests, `bench`, `fuzz`, model tests, `@pairwise`, `@nightly` (spec §20); each with a `run/` case.
- [ ] **T19 — Revision 0024 in the compiler** — numeric conversions and `dec`, with `diag/` and `run/` cases.
- [ ] **T20 — Float engine** — `docs/handoffs/2026-12-03-float-engine.md` §8.
- [ ] **T21 — Measure-first performance baseline** — `docs/plans/2026-12-03-025-bench-harness.md`.
- [ ] **T22 — Plan 021 T4, MCP server** — check what `tools/mcp/` already serves against `docs/plans/2026-11-27-021-tooling.md` T4, then tick or finish.
