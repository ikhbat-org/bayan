# Brief (ccc): bring feat/callbacks-base up to dev for landing

Status: open
Release: unscheduled
Sources: review of `feat/callbacks-base` at `d5a10ea320` (0 HIGH, 0 MEDIUM); owner picks in
`docs/handoffs/2026-12-10-1415-callbacks-build-1-3.md`

**Branch:** `land/callbacks-base`, off `dev`. First `git fetch origin feat/callbacks-base` and `git merge
origin/feat/callbacks-base` (head `90353e429b`) into it. Push `land/callbacks-base` only; do not push
`feat/callbacks-base`, do not touch `dev` or `main`.

## Goal

Make the branch landable on current `dev`: merge `dev` in, move its new codes off numbers `dev` now uses, and fix the
review LOWs below. No new features.

## How

1. Read `AGENTS.md`. Build the compiler: `cc -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w bootstrap/bayan.c
   bootstrap/bayan-rt.c -lm -o tmp/s0`, then `tmp/s0 build --package src -o tmp/bayan src/driver`.
2. The merge of `origin/feat/callbacks-base` into this `dev`-based branch is the "merge dev in" step. Resolve conflicts keeping both sides; progress log and changelog conflicts keep every
   entry. Commit the merge.
3. Codes: check each code the branch adds (BYN2853, BYN3223, and any in the `Owned<dyn I>` commits) against
   `docs/diagnostics-allocated.txt` and the code tables on `dev`. Any taken on `dev` moves to the next free number in its
   range (BYN2853 is expected to become BYN2879; confirm, never assume). Rename everywhere: code tables, `diag/` case
   folders and expected files, `docs/diagnostics/` pages (via the repo's generator), `CHANGELOG.md`, the brief. Same for
   question numbers: if `Q1328` is taken on `dev` in `docs/bayan-questions.md`, take the next free one.
4. LOWs, each with a test that fails before the fix:
   - `src/semantics/region2.byn` (~962) `t41StoredLambda` finds a capturing lambda by the region display-name prefix
     "the lambda on line "; a wording change silently disables BYN3223. Key it on the region kind instead.
   - `src/semantics/region2.byn` (~980) `t41HoldsFunction` doc comment names a union case it does not have. Fix the
     comment (unions and channels reject function payloads: BYN2822, BYN3221).
   - `src/emitter/cprint/channel.byn` (~245) `t86TrySend` with outArg `NULL` drops a returned heap value on a full
     channel. Unreachable today (BYN3201); add a guard or an assert, no new test needed if unreachable — say which.
   - `src/parser/types.byn` (53-57, 78): `ref`/`out` inside a non-function tuple type gives a generic BYN1003; give the
     specific message.
   - `src/semantics/express4.byn` (114, 397): an untyped list/map literal of functions gives BYN2019; check whether the
     intended diagnostic is clearer and fix or leave open with one sentence.
   - BYN2821's message prints "a `out`": make it "an `out`".
5. Run the selectors touched: `tmp/bayan test tests/cases --only 'diag/function-' --only 'diag/lambda-' --only
   'run/function-' --only 'run/channel-try-send' --only 'emit/'`, plus `tmp/bayan test --package src src/parser` and
   `src/semantics`. Expected files only via `BAYAN_UPDATE=1`, never typed.
6. Break-check each fix (undo it so the file's length changes, see its test fail, `git checkout --`).
7. Commits: source + test inputs in one commit, expected files in a separate commit naming the source sha. Do not
   regenerate `bootstrap/`. Conventional prefixes, no AI attribution. Progress log entry. Push the branch.

## Report (last message)

Merge result (conflicts and how resolved), the code/Q renumbering table (old → new), per LOW: fixed (sha, test,
break-check) or left open (why), test counts.
