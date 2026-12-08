# Handoff to a cloud session (ccc): plan 024 steps 2–3 (timed shards), bring to mergeable
Status: open
Release: 0.5.0 (owner 12-06: 0.5.0 carries all pipeline work)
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
`not started`. End with `SHARDS DONE <sha>` and one line per outcome item (done / question).

## Questions
(none yet)
