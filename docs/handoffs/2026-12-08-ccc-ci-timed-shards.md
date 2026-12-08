# Handoff to a cloud session (ccc): plan 024 steps 2–3 (timed shards), bring to mergeable
Status: open
Release: unscheduled (owner 12-06: 0.5.0 carries all pipeline work; 0.5.0 is not in CHANGELOG.md yet, so scripts/docs/check.sh refuses the number)
Sources: docs/plans/2026-12-03-024-ci-speedups.md (steps 1–3, Rules), docs/handoffs/2026-12-08-unmerged-branch-plan.md row 2

Written 2026-12-08 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/ci-timed-shards-ccc`, cut from `feat/ci-timed-shards` (8d69abe25f). That branch holds plan 024 step 1 (compiler
built once per OS) and step 2 (shards split by measured time, `tools/ci/plan-shards.byn`, timings from
`BAYAN_TEST_TIMINGS` in `src/driver/golden.byn`), already gated by a reviewer. It stalled because CI run 47534062117
built the driver for the runner's native CPU and 9 shards died with SIGILL. Q1322 (default baseline CPU) is now on
`dev`, so that cause is gone. The main session cannot see your screen; it reads what you push. Push after each step.

Read `AGENTS.md` first, then the plan file above (whole).

## Outcome wanted, in order

1. **Merge `dev` into this branch.** Expected conflicts: `bootstrap/bayan.c` (take either side, step 2 regenerates it)
   and `src/driver/golden.byn` (keep both: dev's changes and the timings code). Commit the merge as
   `chore: merge dev into feat/ci-timed-shards-ccc`.
2. **Build and regenerate the bootstrap.** Seed only from this branch's own lineage: build `bootstrap/bayan.c` (the
   merged file, or `git show dev:bootstrap/bayan.c` if the merged one does not build) with a C11 compiler or zig, build
   `src/driver` with it, then regenerate (the main session's sequence):
   ```
   cc -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off bootstrap/bayan.c bootstrap/bayan-rt.c -lm -o tmp/seed0
   tmp/seed0 build --mode safe --package src -o tmp/stage0 src/driver
   tmp/stage0 build --package src -o tmp/stage1a src/driver
   tmp/stage1a build --package src -o tmp/bayan src/driver
   tmp/bayan build --emit-c --mode safe --package src src/driver > bootstrap/bayan.c
   cp runtime/bayan-rt.h runtime/bayan-rt.c bootstrap/
   ```
   Then `bash scripts/ci/bootstrap-check.sh` and `bash scripts/ci/bootstrap-fresh.sh dev HEAD` must both pass. Never build with a compiler from another branch or an earlier
   job: a mismatched compiler reports errors that are not this branch's (12-08, rv1208). Bootstrap goes in its own
   commit, `chore(bootstrap): regenerate bayan.c`.
3. **Cherry-pick 31f6f1aed4** (docs: plan 024 step 1 results, run 47534062117 invalid) from `feat/ci-compiler-once`.
   Its author line is a placeholder (`t <t@t>`): amend with `--reset-author`, keep the message.
4. **Run the tests the branch touches**, not the whole suite: `bash scripts/test.sh --only scripts`; the golden runner's
   test blocks (`bayan test --package src src/driver --only golden`, and `--only Shard` / `--only timings` if those
   names match); `bash scripts/ci/plan-shards.test.sh`, `bash scripts/test.test.sh` and `bash scripts/ci/script-tests.test.sh`
   (the branch's changed files: `git diff --name-only dev...HEAD`). Fix what the merge broke; source and expected files in separate commits.
5. **Check ci.yml by reading it** against plan 024 Rules: timings from the latest `main` cache only, never a file in
   git; the `timings-<rid>` save job runs only on a `main` push, only when every shard uploaded its timing file; no job
   over 45 min (spec 019 R17). List any rule the workflow breaks under *Questions*; do not redesign it.
6. **Push** the branch. Do not open a pull request and do not dispatch CI: the main session dispatches
   `gh workflow run ci.yml --ref feat/ci-timed-shards-ccc` and reads the shard timings.

Out of scope: step 4 of plan 024 (docs-only skip), any change to the shard count, `main`, tags, `dev`.

## Status (edit in place, newest state only)
SHARDS DONE 51303adeb (tested tree; this commit adds docs only)
1. Merge dev: done, nothing to merge. `origin/dev` (4f5b1f9ba, 12-05) is already an ancestor of this branch; the branch carries a newer local `dev` (Q1322 at 54cc48c4c) that is not on GitHub's `dev`. No merge commit made.
2. Bootstrap: done, no commit. seed0 from this branch's `bootstrap/bayan.c` → stage0 → stage1a → bayan → `--emit-c` is byte-identical to the committed `bootstrap/bayan.c`; runtime copies identical. `bootstrap-check.sh` OK; `bootstrap-fresh.sh origin/dev HEAD` exit 0.
3. Cherry-pick 31f6f1aed4: question (Q1 below).
4. Tests: done. `plan-shards.test.sh` ok, `test.test.sh` all passed, `script-tests.test.sh` all passed; `bayan test --package src src/driver --only golden` 24 passed, `--only Shard` 2 passed, `--only timing` 2 passed (no name contains `timings`). `test.sh --only scripts`: 2 failures, neither from the branch: `scripts/docs/check.sh` refused this handoff's `Release: 0.5.0` (fixed here), and `scripts/ci/env.test.sh` (unchanged vs `dev`) fails because the cloud container runs as root, so `chmod 555` does not stop `rm` (Q4).
5. ci.yml read against plan 024 Rules: timings only from cache, restored by prefix, no timing file in git; save jobs only on a `main` push, only when all 12 files are present. Deviations listed as Q2, Q3.
6. Pushed.

## Questions
- Q1. 31f6f1aed4 is on no GitHub ref (`git fetch origin 31f6f1aed4` fails; not in any branch after fetching all heads; `origin/feat/ci-compiler-once` ends at 268fe2b3c). Probably unpushed on the Mac. Push it (or the branch holding it) and the cherry-pick is one command.
- Q2. Windows: `Test (Windows)` has `continue-on-error: true`, so `golden-win-x64` succeeds with failing cases and `timings-win-x64` (needs only `golden-win-x64`, not `windows-known-failures`) saves timings from a run with failures. The workflow comment says so on purpose; plan 024 *Saving* says "saves only when the run succeeded". Either the plan gains the Windows exception or `timings-win-x64` also needs `windows-known-failures` to succeed.
- Q3. R17 (no job over 45 min): the golden jobs and `other` (Linux, macOS) keep `timeout-minutes: 55`, as on `dev`, so a 46–55 min job passes. Not introduced by this branch; the timeout does not enforce the cap.
- Q4. `scripts/ci/env.test.sh` fails when run as root (the cloud container): its `chmod 555` entry is still removable. Not this branch's; the test could skip that clause when `id -u` is 0.
