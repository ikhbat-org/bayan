# Brief (ccc): review LOWs in tools/selfhost

Status: open
Release: unscheduled
Sources: `work/todo.md`, every open line naming `tools/selfhost/` (about 70)

**Branch:** `fix/lows-tools-selfhost`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal

Clear the review LOWs filed against `tools/selfhost/`. Take them in file order; stop after 25 handled lines (fixed, not
reproducible, or left open) and report the rest as untouched. For each line: reproduce it first; fix it if it still
holds; if it no longer holds, say why. Stay inside `tools/selfhost/` and its tests: other branches are changing `src/`,
`runtime/`, `lib/std/` and `scripts/ci/` now. A LOW that needs a change there stays open with one sentence why.

## How

1. Read `AGENTS.md`. `grep -n "tools/selfhost" work/todo.md` for the list. Never guess a name.
2. Build the compiler: `cc -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w bootstrap/bayan.c
   bootstrap/bayan-rt.c -lm -o tmp/s0`, then `tmp/s0 build --package src -o tmp/bayan src/driver`. Find how each tool
   is tested (its `*.test.byn`, `scripts/test.sh --only script-tests`) and run only those.
3. Each fix gets a test that fails before the fix. Expected files only via `BAYAN_UPDATE=1`, never typed. A tool that
   needs a host this box lacks (zig, wp1, Windows): leave the line open, say so.
4. Break-check each fix: undo it (change the file's length), see its test fail, restore with `git checkout --`.
5. Commits: one per fix or small group, conventional prefixes, no AI attribution. Do not regenerate `bootstrap/`.
   Remove each fixed line from `work/todo.md` (mark not-reproducible ones with a short reason), `CHANGELOG.md` line,
   `docs/bayan-progress-log.md` entry. Push the branch.

## Report (last message)

Per todo line handled: fixed (sha, test, break-check result), not reproducible (why), or left open (why). Count left
untouched. Test counts.
