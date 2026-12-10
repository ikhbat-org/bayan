# Brief (ccc): review LOWs in runtime/ and src/driver cache and main

Status: open
Release: unscheduled
Sources: `work/todo.md`, open lines naming `runtime/`, `src/driver/cache` or `src/driver/main`

**Branch:** `fix/lows-runtime-driver`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal

Clear review LOWs in `runtime/` (C runtime and its tests) and `src/driver/cache*.byn`, `src/driver/main*.byn`. Take
them in file order; stop after 25 handled lines and report the rest as untouched. Reproduce first; fix if it holds;
say why if not. Stay inside those paths and their tests: other branches are changing `src/semantics/`, the emitter,
`lib/std/`, `tools/selfhost/` and `scripts/ci/`. Any runtime change must keep `runtime/` and `bootstrap/bayan-rt.{h,c}`
apart: edit `runtime/` only, and say in the report that the bootstrap copy needs refreshing at landing.

## How

1. Read `AGENTS.md` and `docs/memory-leaks.md`. `grep -nE "runtime/|src/driver/(cache|main)" work/todo.md` for the
   list. Never guess a name.
2. Build the compiler: `cc -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w bootstrap/bayan.c
   bootstrap/bayan-rt.c -lm -o tmp/s0`, then `tmp/s0 build --package src -o tmp/bayan src/driver`. Runtime tests:
   `bash runtime/tests/run.sh`. Driver tests: `tmp/bayan test --package src src/driver --only '<block prefix>'`.
3. Each fix gets a test that fails before the fix (a runtime C check, a `test` block, or a `run/` case). Expected
   files only via `BAYAN_UPDATE=1`, never typed. A line that needs macOS, Windows or a remote host: leave it open, say so.
4. Break-check each fix: undo it (change the file's length), see its test fail, restore with `git checkout --`.
5. Commits: source + test inputs in one commit, expected files in a separate commit naming the source sha.
   Conventional prefixes, no AI attribution. Do not regenerate `bootstrap/`. Remove each fixed line from
   `work/todo.md`, `CHANGELOG.md` line, progress log entry. Push the branch.

## Report (last message)

Per todo line handled: fixed (sha, test, break-check result), not reproducible (why), or left open (why). Count left
untouched. Test counts, including `runtime/tests/run.sh` ok/failed/skipped.
