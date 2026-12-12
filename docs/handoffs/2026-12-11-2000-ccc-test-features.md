# Brief (ccc): spec §20 test features: property tests, then model tests, then fuzz
Status: done (tasks 1 and 3; task 2 not built, see *Questions*)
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

Done 2026-12-11 on `feat/test-features-property` (pushed, not merged). Tasks 1 and 3 built; task 2 not built (see *Questions*).

**1. Property tests.** Commits: `df64cc26b` source, `f36326b62` runtime.byn, `6e0be27d2` inputs, `d0d173cb9` expected output,
`0a6887ae2` BYN2873/BYN2874 pages, `dc5713fc6` regenerated diagdocs/DIAGNOSTICS, `27bc60579` spec (partial, Q1373), STATUS,
changelog, tasklist. Cases: `run/property-requires-shrink.test` (planted bug, shrunk from 1000 to 301), `parse/property`,
`diag/property-parameter.test` (5 × BYN2873), `diag/property-with-cases.test` (2 × BYN2874), `emit/run-c` (one new digest,
no other changed). Break-check (one rebuild, four length-changing edits, restored with `git checkout --`): all four cases
failed.

**2. Model tests.** Not built (see *Questions*).

**3. Fuzz tests.** Commits: `ce0fd1d02` source, `caf5c5b9a` runtime.byn, `3b28eb5e8` inputs, `1e331fc00` expected
output, `7c6fb41f2` regenerated diagdocs/DIAGNOSTICS, `555b2937b` BYN2875 page, BYN2874 wording, spec (partial, Q1374),
STATUS, changelog, tasklist. Cases: `run/fuzz-minimize.test` (planted bug, minimized from 7 bytes to `","`), `parse/fuzz`,
`diag/fuzz-parameter.test` (3 × BYN2875, 1 × BYN2874), `emit/run-c` (one new digest). Break-check (one rebuild, three
edits, restored): all three cases failed. The property cases still pass unchanged after the BYN2874 format change.

**End.** `2bc131b8f` regenerated `bootstrap/` (bayan.c, runtime copies); `scripts/ci/bootstrap-check.sh` OK. `diag/` 1384
passed, 1 pending; `manifest/` 38, `diag-json/` 2. `bash scripts/test.sh --only bayan`: lexer 27, parser 72, sabk 63,
semantics 499, stdin 1, lib/std all pass; `src/driver` 1244 passed, 17 failed, 3 pending: the same 17 fail on the branch
base `3fb514c44` (built from the base's own compiler): unreadable-file tests running as root, `out/dist.tree` needing zig,
Windows-path, L023/L025, interrupt. `src/emitter` 617/618: `main's --package, --many and --time` failed once and `main's
options and their exit codes` once on a rerun; both write `tmp/t29emi-main` in parallel; 618/618 with `--jobs 1` and on a
second parallel run. Not run: the full `scripts/test.sh`, `cli/`, `sem/`, `emit-c/` selectors, Windows, wp1/wlt1, law
enactment.

## Questions

- **`model test` (task 2): not built.** Spec 023 OQ11, resolved by the owner 2026-11-17: `model test` stays in Phase 6
  behind a revision that defines `Op<T, E>` and the `model test` body grammar (`real = …`, `ops = [Cart.addOp, …]`,
  `check …`); `xOp` and derivations are not in 0.5 either. Building it would invent that grammar. Option implemented: none;
  the spec keeps `(not in 0.5: model test declarations)`. Alternative: write that revision first.
- **`bench`: not built.** `bench "x" { measure e }` is BYN1012 today; spec 023 T2.13 (`cli/` case `BenchPrintsMeasure`).
  **`@pairwise` and `@nightly`: built** on `dev` before this branch.
- **Q1373 (property) and Q1374 (fuzz)** list every choice. In short: generators only for integers, `bool` and range-ruled
  integer distincts (alternative: enums, strings, spans, structs); 100 property cases and 500 fuzz inputs, seeded by the
  title (alternative: a `--seed` or a budget in `package.byn`); nothing saved into `testdata/` or replayed from it, since §20
  names no path or format and the golden runner's working directory is the repository root (alternative:
  `testdata/property/<title>` and `testdata/fuzz/<title>/<name>` beside the package root, replayed first); a fuzz input is
  one `string` (alternative: `Span<u8>`). A case's coverage (a child process) is not merged into the block's.
- **Type-first locals:** L22 is not on this branch's base, and `i64 n = 0` is BYN1043 in `src/` today, so new locals are
  untyped `let`/`var`, which L22 leaves unchanged.
- **Numbers:** BYN2873–BYN2875 and Q1373–Q1374 were the next free ones here; a parallel branch may take the same.
- **Brief names:** `scripts/selfhost/bootstrap-check.sh` does not exist; `scripts/ci/bootstrap-check.sh` was run.
- **Commit order:** `7c6fb41f2` (regenerated diagdocs with BYN2875) comes before `555b2937b` (the BYN2875 page), so
  `gen-driver-files.sh --check` fails at `7c6fb41f2` alone; not rewritten, since that needs a force-push.
- **Not updated:** `site/content/ref-diagnostics.page` and `book-12-testing.page` (BYN2873–BYN2875, `property`, `fuzz`).
