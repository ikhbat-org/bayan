# Tasklist — bayan

Every task for the body of work underway. This file stays put: the `status/` trio is a three-deep window over
it, and only the ticks change. `todo.md` is the unscheduled backlog; spec task lists (`docs/specs/<NNN>-*/<NNN>-tasks.md`)
hold the detail and are pointed at, not copied. Previous list: `archive/2026-12-10-tasklist-before-release-051.md`.

## Current work: the foundation for Lawh and Midad (owner, 2026-12-10)

Goal: Bayān is the foundation Lawh and Midad build on. Done for this phase, each checked by the consumer: (a) Lawh opens
its macOS window, shapes and draws text through CoreText and reads input from Bayān through FFI, with its Swift host
deleted; (b) Midad imports Lawh as a declared package dependency, no symlink; (c) both pin a published Bayān tag, one
patch release per landed foundation item. Consumer asks on `~/Developer/ikhbat.org/coordination.md` set the order; read it
at session start and after each merge, move bayan's lines to Taken/Done.

- [x] **T1 — Release 0.5.1** — published 2026-12-10 (GitHub release v0.5.1); Midad pins it. Done when: PR #12 (`chore/release-0.5.1`) is green and merged, v0.5.1 is tagged and published (the owner merges and tags), then installed here with `bayan --version` and `bayan doctor` passing. 0.5.0 was tagged but never published (release run failed); the owner chose 0.5.1 on 2026-12-10, with the L058 reword.
- [ ] **T7 — Spec 023 #17, C FFI (and derive)** — done when: Lawh replaces its Swift host and its demo still runs; plus Lawh's board items (frameworks in `@link`, `c_double`/`c_float`, `@cLayout` by value, one symbol under several signatures, opaque handles, glyph/advance arrays) and `feat/023-ffi` (T4.1–T4.5, T4.7) and `feat/023-derive` are reviewed (code review + Neon review of the C side, owner 2026-12-10) and merged after 0.5.1. FFI: the ccc session pushed nothing in 11 h; since 2026-12-10 it is built locally by worker `ffi-023` in `.worktrees/feat-023-ffi`, run 1 = gap list + T4.1 + T4.2. Lawh's window waits on it (native shim meanwhile). Unblocks 027 T143. 2026-12-11: FFI merged on dev 3598b48a9b, ships in v0.5.2 (PR #15); Lawh gaps (a)/(c) on dev 3feaedb43d, `@link(os:)` 829e309cee, Q1365 70451348d9, all 0.5.3. Open until Lawh merges P3 (`feat/p3-ffi-platform`) on a tag.
- [ ] **T25 — Release 0.5.2** — done when: PR #15 is green and merged, the v0.5.2 tag is moved to the merged main (owner), the release run publishes, and it is installed here (`bash tmp/rel052/install.sh 0.5.2`). ddc on the release tree green (run 48730179806). 2026-12-11: PR #16 merged (main 21015bf8e3), owner moved the tag; release run 48763737433 being watched; then install, board line, site/ docs PR to main.
- [ ] **T26 — Lawh's AppKit test breaks (board 2026-12-11)** — done when: each break is fixed on dev or decided by the owner, and Lawh is told the sha. All Lawh callback cases pass on dev 18105cdc84. (a) `T*?`/`cstr?` parameters in C callback types (blocking): writer `fix-callback-nullable`. `@cLayout` function-typed fields laid out as `{fn, env}`: refused as BYN2890 (Q1379), writer `fix-clayout-fn-field`, gating; Neon ask on real C function-pointer fields pending. (b) program-level mutable state, (c) `@cLayout` pointer deref/address-of, (d) stdout lost at C `exit()`, (e) try/catch claim: design doc in ccc, brief `docs/handoffs/2026-12-11-2100-ccc-ffi-state-pointers.md`, then owner picks.
- [ ] **T27 — L22 type-first locals, land** — done when: ccc `feat/l22-land` (brief `docs/handoffs/2026-12-11-1455-ccc-l22-land.md`) reports done, is reviewed and landed with split commits. 2026-12-11: brief Status partial, still pushing. 027 phase 2 w5/w6, LOW sweep 2 and the spec 031 build start after it (it rewrites most `.byn` files).
- [ ] **T28 — Spec 031, `comptime if` on the build target** — done when: built per `docs/specs/031-*` after L22 lands (OQs decided 2026-12-11).
- [x] **T23 — Package dependencies on local paths** — built: dev 577ef240c9, Lawh's follow-ups (dep's own grammar, `package.byn` not a source) 4026e1f629; Lawh verified, Midad moves when it pins a tag that has them. — done when: Midad imports Lawh as a declared dependency on a sibling directory with no symlink (board ask from Lawh). Spec section first, owner approves, then build; patch release. 2026-12-10: spec text and all owner questions decided (dev 5f19a52d17); build running in ccc `feat/path-deps` (session_01D8dMh824AnDohKdKiaRFT5), brief `docs/handoffs/2026-12-10-1245-path-deps-build.md`.
- [x] **T8 — Stored callbacks, design options** — done when: the design doc is written (local worker from the ccc brief `docs/handoffs/2026-12-10-0000-ccc-callback-options.md`, branch `docs/ccc-callback-options`; the ccc session is silent) and the owner has picked an option. Needed for timers, display links and event-driven UI; not for Lawh's first window. Done 2026-12-10: owner picked C + `Owned<dyn I>` (rounds 1–3); spec text and 13 build tasks in `docs/design/2026-12-10-stored-callbacks-options.md`, built on `feat/023-ffi` after FFI lands.
- [ ] **T24 — Std pieces from board asks** — done when: each consumer ask (e.g. `std.text` graphemes, normalization) is spec'd and built with the smallest API that serves it. Only from board asks.
- [ ] **T2 — Dev batch PR #11** — done when: `chore/dev-batch-2026-12-09` is refreshed from `dev` after #12 merges, CI is green once, and the owner merges it.
- [ ] **T3 — Bring back the ccc review results** — done when: the review sessions for 020 T2, 020 T13b, 029 interrupt, 029 assert-diff and 027 P2 w1–w3 have pushed, each branch is read, tested, reviewed (0 HIGH / 0 MEDIUM) and merged, or relaunched if still silent. Session ids: `tmp/ccc1209/review-sessions.txt`. No pushes as of 2026-12-10 afternoon; the callback canary (session_01D8dMhAGCH6SXBygccUiMMA) is silent too. Owner checks a session page before any relaunch. 2026-12-10 late: the eight reviews were recovered as `ccc-review/<slug>` refs; 020 T13b merged (acfdb2cc79; Linux cache-on run of the docs part still owed on wp1); 029 interrupt + assert-diff conflict with 027 `Io.start`, being merged up in ccc `merge/029-up` (session_01D8dMh7ts5GjSrFxD6poQSL); 027 P2 w1–w3 wait.

## Waits unless a consumer blocks on it (owner, 2026-12-10)

- [ ] **T4 — Fil-C option (c), fiber thread backend** — done when: `feat/filc-fiber-thread` is merged (owner 2026-12-09: 0.5.1; SIGPIPE option A guarded). Landed on the branch at 028f1ed68f with wp1 golden and runtime passing.
- [ ] **T5 — Fil-C option A, nightly** — done when: goldens run under the Fil-C-built compiler on wp1 (`filc.sh --compiler`, fixed in 9003a4a434) and the result is recorded.
- [ ] **T6 — Spec 027 phase 2** — done when: the phase 2 tasks in `docs/specs/027-concurrency/027-tasks.md` are done (100 open on 2026-12-10).
- [ ] **T9 — Hover plan 028 T0** — done when: the Linux repeat on wp1 is measured (macOS done, A2-lite by owner rule 1).
- [ ] **T10 — Interleaving fuzz rerun** — done when: cases 0–20 rerun on wp1 on an idle host (triage: the build failures and stdout loss were the disk filling up).

## Waiting on the owner

- [x] **T11 — BAYAN_CC (#88)** — Neon and Fable both pick option 2 (make the PATH hit absolute); they differ on the doctor test shape (golden vs helper). Done 2026-12-10: merged cb5ad24f50 (option 2 + pure doctor unit test; split source/tests/expected/bootstrap).
- [ ] **T12 — Open asks** — Fil-C (c) target version, M1 Max reference machine, Lawh 003 Q6/Q8 and RI>128, Midad 002/003 questions, std.text normalization.

## Carried over (open specs and earlier queue)

- [ ] **T13 — Spec 029 rest** (17 open) — `docs/specs/029-parallel-tests-assert-diff/029-tasks.md`.
- [ ] **T14 — Spec 020 rest** (4 open; T15 deferred) — `docs/specs/020-test-result-cache/020-tasks.md`.
- [ ] **T15 — Spec 025, LLM eval set** (19 open) — `docs/specs/025-llm-eval-set/025-tasks.md`.
- [ ] **T16 — Spec 015, tooling ports** (2 open) — `docs/specs/015-tooling/015-tasks.md`.
- [ ] **T17 — Spec 030, generators** (1 open) — `docs/specs/030-generators/030-tasks.md`.
- [ ] **T18 — Spec'd test features not built yet** — `@cases(constList)`, property tests, doctests, `bench`, `fuzz`, model tests, `@pairwise`, `@nightly` (spec §20); each with a `run/` case. 2026-12-10: ccc `feat/test-cases-const-list` (session_01D8dMhASAop67YnSLCghU1q) and `feat/doctests` (session_01D8dMh9cUPpk7BRzSv7aJjJ). 2026-12-11: doctests landed; property tests built on `feat/test-features-property` (partial: integer, `bool`, range-ruled distinct parameters; no `testdata/`, Q1373) and fuzz tests (partial: one `string` parameter; inputs kept in `Test.tempDir()`, not `testdata/fuzz/`, Q1374), landing via `land/test-features-1211`; `model test` stays behind spec 023 OQ11's revision; `bench` not built.
- [ ] **T19 — Revision 0024 (waits) in the compiler** — numeric conversions and `dec`, with `diag/` and `run/` cases. 2026-12-10: conversions in ccc `feat/rev0024-conversions` (session_01D8dMhAy7e7cbFkSxooz7PZ); `dec` after it. 2026-12-11: `dec` fix (`feat/rev0024-dec`, Q1375–Q1378) gated, land branch built (bootstrap ade33de57f), `diag/dec` `run/dec` `parse/dec` 21 passed; merging after dev's pre-push.
- [ ] **T20 — Float engine** — `docs/handoffs/2026-12-03-float-engine.md` §8. 2026-12-10: F0 + F1 in ccc `feat/float-f0-f1` (session_01D8dMhAjJSGTiFeqfL4Um31). 2026-12-11: F2 (engine in the runtime C, not routed) in ccc `feat/float-f2`; F3 waits for L22 to land and for revision 0030 (`docs/float.md` open question 5).
- [ ] **T21 — Measure-first performance baseline (waits)** — `docs/plans/2026-12-03-025-bench-harness.md`.
- [x] **T22 — Plan 021 T4, MCP server** — check what `tools/mcp/` already serves against `docs/plans/2026-11-27-021-tooling.md` T4, then tick or finish. Done 2026-12-10 (ccc `feat/mcp-driver-shim`, session_01D8dMh8MJoA4D2fThHMaqfc): every T4 sub-bullet holds; the child-on-PATH lookup got its transcript (`child-on-path`); `bayan mcp` shim in `src/driver/mcp.byn` (`$BAYAN_MCP`, else `bayan-mcp` on PATH; Q1328), 28 sessions pass through it.
