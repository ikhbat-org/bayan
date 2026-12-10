# Brief (ccc): review LOWs in tools/mutate and tools/fuzz

Status: open
Release: unscheduled
Sources: `work/todo.md`, open lines naming `tools/mutate` or `tools/fuzz`

**Branch:** `fix/lows-mutate-fuzz`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal

Clear the review LOWs filed against the mutation and fuzz tools. Reproduce each first; fix it if it still holds; say
why if not. Stay inside `tools/mutate/`, `tools/fuzz/` and their tests (and `src/driver/mutate*.byn` only where a line
names it): other branches are changing `src/semantics/`, the emitter, `runtime/`, `lib/std/`, `tools/selfhost/` and
`scripts/ci/`. A LOW that needs a change elsewhere stays open with one sentence why. Do not start a full mutation run.

## How

1. Read `AGENTS.md`. `grep -nE "tools/(mutate|fuzz)|src/driver/mutate" work/todo.md` for the list. Never guess a name.
2. Build the compiler: `cc -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w bootstrap/bayan.c
   bootstrap/bayan-rt.c -lm -o tmp/s0`, then `tmp/s0 build --package src -o tmp/bayan src/driver`. Find each tool's
   own tests and run only those; a small fuzz run (seconds, fixed seed) is fine.
3. Each fix gets a test that fails before the fix. Expected files only via `BAYAN_UPDATE=1`, never typed.
4. Break-check each fix: undo it (change the file's length), see its test fail, restore with `git checkout --`.
5. Commits: one per fix or small group, conventional prefixes, no AI attribution. Do not regenerate `bootstrap/`.
   Remove each fixed line from `work/todo.md`, `CHANGELOG.md` line, progress log entry. Push the branch.

## Report (last message)

Per todo line: fixed (sha, test, break-check result), not reproducible (why), or left open (why). Test counts.
