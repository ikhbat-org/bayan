# Handoff to a cloud session (ccc): spec 027 law proofs L059, L060, L062, L063
Status: open
Release: unscheduled (planned for 0.5.0)
Sources: docs/laws/README.md (format, tags, `proof:`/`check:` fields), docs/laws/059–063, spec 027 R2, R4, R6, R6b

Written 2026-12-07 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/027-laws-enact`, cut from the merge of wave 2 B into `feat/027-effects` (55cc1cc3a3) plus the commit where the
owner enacted these four laws. Waves 1 and 2 (scopes, limits, deadlines, cancel sources, channels) are merged there.
Wave 3 A (`Io.Blocking`, `Io.Simulated`) runs on another branch at the same time; do not touch its files
(`src/emitter/cprint/program.byn`, the scheduler parts of `runtime/bayan-rt.c`).

The main session cannot see your screen. It only reads what you push to this branch. Push after each law.

## Task: one proof per law, in this order

For each law: read the law file whole, write a test tagged with the law id that checks the *Statement*, run it green,
then break the code it covers with the smallest edit that violates the statement, see the test fail naming the case,
and restore with `git checkout -- <file>` (commit the green test first). Then edit only the law file's `proof:`,
`check:` and a `## Proof notes` line naming the mutation and what the failure said. One commit per law:
`test: prove L0NN <title>`.

| Law | Kind | Shape |
|---|---|---|
| L063 sibling borrows are exclusive | guard | a `diag/` table, one case per row the statement names (parent touches a lent local before join; sibling writes while another reads; read-while-read accepted). Precedent: `tests/cases/diag/l052-*`. |
| L059 no child outlives its scope | invariant | a runtime C test in `runtime/tests/` over seeded random exit paths (normal end, `return`, `break`, error, deadline, cancel); after each scope exit, the live-child count of that scope is 0. Plus one `run/` case per exit form if none exists. |
| L062 live children never exceed the limit | invariant | runtime C test: random spawn/finish sequences under `limit: n` for several n; assert live ≤ n at every spawn entry. |
| L060 cancel caught only by its scope | property | `run/` cases for each catch form the statement names (`catch` on the suspended call, `catch switch`, `catch` binding a value) plus nested scopes (inner scope joins its children, unwind ends at the outermost canceled scope). |

`check:` must run only that law's test and work from a clean checkout; follow the existing `check:` lines in
docs/laws/04*.md and 05*.md (built compiler via `scripts/ci/bootstrap-check.sh`).

## Rules

- A test that shows the code violates a law is a finding, not a failure: stop on that law, write it under
  *Questions* with the failing input, and go to the next law. Never weaken an assertion to pass.
- Do not edit a law's *Statement* or `status`; they are the owner's.
- Expected files come from running the compiler (`BAYAN_UPDATE=1 bayan test tests/cases --only '<kind>/<class>/'`),
  never typed by hand. `.byn` cases and expected files in separate commits.
- Run only the selectors you touch; the main session runs full suites on the VM, wp1 and wlt1.
- The `in` parameter modifier is redundant (spec §10): leave it out of new code.
- Push only this branch; do not merge, rebase onto other branches, or force-push.

## Status

Status line (edit in place, newest state only): `done, pushed to feat/027-laws-enact`. Each of the four laws holds, has a test and a
mutation that the test catches, and has `proof:`, `check:` and *Proof notes* filled in; no law was found violated. L063 `diag/l063-sibling-borrows-{rejected,accepted}`
(22 rejected rows, 6 accepted); L059 `runtime/tests/fiber-l059.c` plus the exit-form run/ cases; L062 `runtime/tests/fiber-l062.c`
plus the existing `run/scope-limit*`; L060 `run/l060-{catch-forms,nested-scopes}`. `runtime/tests/run.sh`: 38 ok, 0 failed, 15 skipped on
Linux x86-64; Windows and macOS were not run.
FIX1 (review of 4e79a4b6e8..bf543dddf5): (1) the `both` round of `run/l060-nested-scopes` now cancels the inner and then the outer
source from one fiber with no suspend point between; `.stdout` rewritten by `BAYAN_UPDATE=1`. (2) The L060 mutation was redone in
scope, in `byn_scope_exit`: `!byn_scope_cancel_is_mine(s)` became `false`, applied to the runtime copy the compiler embeds,
src/driver/runtime.byn:8269. Editing runtime/bayan-rt.c alone leaves the compiled programs unchanged. nested-scopes fails at line 3;
catch-forms passes (it has no inner scope). The emitter mutation is kept as a second line. (3) L059 `check:` also runs the
exit-form run/ cases (11 cases, all passing). LOWs: L060's counterexample prose (Question 2) is for the owner; L059's Proof notes
now quote the current driver's output (five lines, then the panic). FIX1 DONE d7f0ea7f0b

## Questions

1. The bootstrap is stale on this branch. `bootstrap/bayan-rt.{h,c}` differ from `runtime/` (no `byn_cancel_source_*`), and
   `bootstrap/bayan.c` is not what `src/driver` emits (first difference at line 74, `emitter/cprint/channel.byn`), both since the w2b
   merge 55cc1cc3a. So `scripts/ci/bootstrap-check.sh` exits 1 here, and every `check:` that starts with it fails on this branch,
   including the new ones for L060, L062 and L063, until `bootstrap/` is regenerated (land.sh). The stage-1 binary it builds still
   works and is what these proofs ran with. L059's `check:` needs only `cc`.
2. L060's *Counterexample looks like* (owner's section, not edited) does not compile as written: `var (sender, receiver) =
   Channel<i32>.open(capacity: 1)` is BYN1001, and `spawn sendBlocked(ref sender)` on a pattern binding is BYN2783.
   `run/l060-catch-forms` keeps its shape with `switch move channel { case (let sender, let receiver): … }`, and the child takes
   `move Sender<i32>` and fills the buffer itself before the send that parks.
