# Brief (ccc): independent review and fixes for `feat/rev0024-conversions`
Status: open
Release: unscheduled
Sources: the branch's own progress-log entry and handoff lines; `work/todo.md`

**Branch:** `review/rev0024-conversions`, off `dev`. Push that branch only; do not merge into `dev` or `main`, do not push `feat/rev0024-conversions`.

## Goal
An earlier cloud session pushed `feat/rev0024-conversions` to this mirror. Nobody has reviewed it yet. It implements the revision 0024 conversions (docs/revisions/); check it against that revision's text.
Bring it into this branch, review it independently, fix every HIGH and MEDIUM finding, and record the LOWs, so it
can land through the normal gate (0 HIGH / 0 MEDIUM).

## How
1. `git fetch origin feat/rev0024-conversions`, then `git merge --no-ff FETCH_HEAD -m "Merge branch 'feat/rev0024-conversions' into review/rev0024-conversions"`.
   On a conflict with `dev`: resolve keeping both sides' content (docs files: both entries; code: read both), and say
   which files in the report. The change under review is `git diff $(git merge-base HEAD^1 HEAD^2)..HEAD^2 -- . ':!bootstrap/bayan.c'`.
2. Read `AGENTS.md`, `docs/lessons/for-ai.md`, the spec sections and todo lines the diff touches.
3. Review with two lenses, one after the other:
   - correctness: logic errors, edge cases, state that can desync, error paths that swallow, tests that assert
     nothing or whose expected lines were typed by hand instead of recorded from the implementation;
   - consequence: data races and signal safety (runtime C), resource leaks, platform gaps (Linux/macOS/Windows), and
     what the change breaks elsewhere that the diff does not show (grep callers).
   For each todo line the branch marks resolved, check the fix is real and tested.
4. Before you count a finding, try to show it wrong: run the code, a probe in `tmp/`, grep the symbol. Keep only
   findings you could demonstrate or that are evident from the code; say which.
5. Fix every HIGH and MEDIUM with a test that fails when the fix is reverted (break-check: revert changing the file's
   length, see it fail, `git checkout --` to restore). Source and expected outputs go in separate commits; an
   expected-output commit names its cause sha. Do not commit `bootstrap/bayan.c`; the landing regenerates it. Never
   guess API, flag or file names. Build the compiler from `bootstrap/` as `scripts/pinned-bayan.sh` does.
6. Run the selectors the diff touches (`bayan test tests/cases --only '<kind>/<class>/'`, the touched packages'
   `test` blocks, touched `*.test.sh`), plus `bash scripts/ci/golden-commit-check.sh` over the branch range.
   Report counts.
7. LOWs go to `work/todo.md` (one line each: file:line, defect, "review 2026-12-10 rev0024-conversions").
8. Write `docs/handoffs/2026-12-10-1724-ccc-review-rev0024-conversions-result.md`: a table Severity | file:line | finding |
   failure scenario | evidence (ran / read) | fixed in (commit); then test commands with pass/fail counts, the
   break-checks, conflicts resolved, open points for the owner. Set this brief's Status to done. Commit with
   conventional prefixes, no AI attribution; push.

## Report (last message)
Counts by severity (found / fixed / to todo), test results with counts, break-checks, anything left open.
