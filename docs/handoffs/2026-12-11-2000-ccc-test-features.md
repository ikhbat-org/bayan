# Brief (ccc): spec §20 test features: property tests, then model tests, then fuzz
Status: open
Release: unscheduled
Sources: docs/bayan-spec.md §20 (search for 'not in 0.5' near property, model test, fuzz), work/tasklist.md T18

**Branch:** `feat/test-features-property`, off `dev`. Push that branch only; do not merge into `dev`, do not touch `dev` or `main`,
never force-push.

Written 2026-12-11 by the main session. It reads only what you push: push after every task.

## Goal
`@cases(constList)` and doctests are on `dev`. Build, in order, the §20 test features still marked "not in 0.5":
1. **Property tests** (generators, shrinking, the seed and replay rules §20 gives).
2. **Model tests** (`model test` declarations).
3. **Fuzz** (`fuzz` declarations; findings minimized into `testdata/fuzz/<test>/` with a name and a reason).
Each: parser, checker, runner, a `run/` case, `diag/` cases for misuse, and the spec's "not in 0.5" clause removed
for what you built. If §20 leaves a choice open, implement the most conservative option and add a
`docs/bayan-questions.md` entry. `bench`, `@pairwise`, `@nightly`: check whether they are built; if not, list them
under *Questions*, do not build them.

## Rules

- Read `AGENTS.md` first. The spec and plan named above are the source; port, do not invent; no fallback for an
  unported sibling. Never guess names (APIs, flags, files): grep for them; if unsure, say so under *Questions*.
- L22 (type-first locals) is landing on `dev` in parallel: write every new local in the type-first form
  (`i64 n = 0`, not `var n = 0` where L22 removes it; follow `docs/bayan-spec.md` and `bayan format --input-forms`).
- Source, test inputs, expected outputs, regenerated files and `bootstrap/bayan.c` go in separate commits. An
  expected-output commit names the source commit that caused it. Expected output comes from running
  (`BAYAN_UPDATE=1 bayan test tests/cases --only '<kind>/<class>/'`), never typed; read every rewritten file.
- Every new diagnostic needs a `diag/` case, every runtime feature a `run/` case. Read `docs/memory-leaks.md` before
  writing a walk, cache, queue or child-process capture.
- Tests: only the selectors you touch, plus `bash scripts/test.sh --only bayan` and
  `bash scripts/selfhost/bootstrap-check.sh` at the end. A failure that also fails on plain `dev` is not yours (say
  which). Not yours: Windows runs, the full `scripts/test.sh`, wp1/wlt1 runs, law enactment (owner).
- Break-check each new test: revert the change with a length-changing edit, see the test fail, restore with
  `git checkout --`.
- `bootstrap/bayan.c` regenerated once at the end, on its own commit, if `src/` changed.
- The `in` parameter modifier is redundant (spec §10): leave it out. Conventional commit prefixes, no AI attribution.
- Tick tasks in the tasks file as they land; `CHANGELOG.md` `## [Unreleased]` lines; one entry in
  `docs/bayan-progress-log.md`. Push after every task. Stop at a task boundary; never leave a half task.

## Report (last message, and in *Status* below)

Per task: commits, tests with counts, break-checks, what was not run. Open points under *Questions*, each with the
option you implemented and the alternative.

## Status

## Questions
