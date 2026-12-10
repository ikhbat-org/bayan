# Brief (ccc): independent review and fixes for 029-interrupt
Status: done; record (the review ran; result in `docs/handoffs/2026-12-10-ccc-review-029-interrupt-result.md`)
Release: unscheduled
Sources: `docs/handoffs/2026-12-09-ccc-029-interrupt.md`; decisions 2026-12-03-016 and -017; `docs/specs/029-parallel-tests-assert-diff/029-{spec,plan,tasks}.md`

**Branch:** this branch (`docs/ccc-review-029-interrupt`). Push your commits to the branch this session gives you; do not merge, do not
touch `dev`, `main` or `feat/027-effects`.

## Goal
An earlier cloud session did spec 029 T5, T6 and T9, interrupt forwarding (runtime, driver, Rt.Internal.runGroup) and pushed it as `7ab3273322` (handoff `docs/handoffs/2026-12-09-ccc-029-interrupt.md`, read its Status and Questions).
Nobody has reviewed it yet. Review commits `4df7f1581c..7ab3273322` independently, fix every HIGH and MEDIUM finding, and record
the rest, so the work can land through the normal gate.

## How
1. Read `AGENTS.md`, `docs/bayan-spec.md` sections the diff touches, the handoff above, and the spec/plan/tasks files
   it names. Read `docs/lessons/for-ai.md`.
2. `git diff 4df7f1581c..7ab3273322 -- . ':!bootstrap/bayan.c'` is the change. Review it with two lenses, one after the other:
   - correctness: logic errors, edge cases the spec names, state that can desync, error paths that swallow, tests
     that assert nothing or take their expected lines from somewhere other than the implementation;
   - consequence: data races and signal safety (runtime C), resource leaks, platform gaps (Linux/macOS/Windows),
     and what the change breaks elsewhere in the repo that the diff does not show (grep callers).
   Also check each task the handoff ticks against its done-when line in the tasks file, and each Questions entry
   against the spec: is the option taken the conservative one?
3. Before you count a finding, try to show it wrong: run the code, write a probe in `tmp/`, grep the symbol. Keep
   only findings you could demonstrate or that are evident from the code; say which.
4. Fix every HIGH and MEDIUM with a test that fails when the fix is reverted (break-check: revert, see it fail,
   `git checkout --` to restore). Compiler or runtime source and test expected outputs go in separate commits.
   Do not commit `bootstrap/bayan.c` regenerations; the landing regenerates it. Never guess API, flag or file names.
   Port, do not invent: no fallbacks for unported parts.
5. LOWs go to `work/todo.md` (one line each: file:line, defect, "review 2026-12-10 029-interrupt").
6. Write `docs/handoffs/2026-12-10-ccc-review-029-interrupt-result.md`: a table Severity | file:line | finding | failure
   scenario | evidence (ran / read) | fixed in (commit) ; then the test commands you ran with pass/fail counts, the
   break-check results, and open points for the owner. Commit with conventional prefixes, no AI attribution; push.

## Report (last message)
Counts by severity (found / fixed / to todo), test results with counts, break-checks, anything left open.
