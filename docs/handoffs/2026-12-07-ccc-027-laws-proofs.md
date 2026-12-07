# Handoff to a cloud session (ccc): spec 027 law proofs L059, L060, L062, L063
Status: open
Release: 0.5.0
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

Status line (edit in place, newest state only): `open`.

## Questions

(none yet)
