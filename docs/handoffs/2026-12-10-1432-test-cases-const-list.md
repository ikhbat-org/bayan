# Brief (ccc): `@cases(constList)`, `@pairwise`, `@nightly` (tasklist T18, part 1)

Status: open
Release: unscheduled
Sources: docs/bayan-spec.md §20 (Testing): the `@cases(...)` bullet ("not in 0.5: `@cases(constList)`") and the
`@pairwise` / `@nightly` examples

**Branch:** `feat/test-cases-const-list`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal

1. `@cases(name)` where `name` is a module-level `const` list (of single values or tuples matching the test's
   parameters): each element is a separate test, reported with its values exactly as literal `@cases` is today.
2. `@pairwise` on a test whose parameters are all `bool` or enums: runs an all-pairs covering set (deterministic, same
   set every run), each combination reported like a case.
3. `@nightly` on a test block: skipped by a plain `bayan test` (reported as skipped, with the count), run when the
   existing nightly switch is on. Grep `src/semantics/manifest.byn` and the test runner for how nightly is selected
   today; if no switch exists, add `bayan test --nightly` and say so.

Where §20 is silent (pairwise over a non-enum type, `@cases` and `@pairwise` together, `@nightly` on a non-test), take
the conservative answer (a compile error with a new diagnostic) and note it in `docs/bayan-questions.md`. Drop the
"(not in 0.5: `@cases(constList)`)" marker from §20 when it is built.

## How

1. Read `AGENTS.md`, §20, and the current `@cases` path (grep `cases` in `src/parser/`, `src/semantics/`,
   `src/driver/`). Never guess a name. New diagnostics take the next free code from `docs/diagnostics-allocated.txt`,
   each with a line there and a `docs/diagnostics/` page.
2. Tests: `run/` (or the test-runner golden kind the existing `@cases` cases use: find them first) for each feature,
   including a failing case's report line; `diag/` for every new error (count mismatch, non-const list, wrong element
   type). Run only the selectors you touch. Expected files come from the compiler (`BAYAN_UPDATE=1 ...`).
3. Break-check each feature: change the code so it no longer holds (change the file's length), see its case fail,
   restore with `git checkout --`.
4. Commits: source and case inputs in one commit, expected files in a separate commit whose message names the source
   commit's sha. Conventional prefixes, no AI attribution. Do not regenerate `bootstrap/bayan.c`. `CHANGELOG.md` line,
   `docs/bayan-progress-log.md` entry. Push the branch.

## Report (last message)

The change by file and feature, test counts per selector, each break-check and its result, the pairwise algorithm and
its set size for a 3×2×2 example, every conservative choice, and anything left open.
