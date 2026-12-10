# Brief (ccc): review LOWs in scripts/ci

Status: open
Release: unscheduled
Sources: `work/todo.md`, every open line naming `scripts/ci/` (about 37)

**Branch:** `fix/lows-scripts-ci`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal

Clear the review LOWs filed against `scripts/ci/`. For each line: reproduce it first; fix it if it still holds; if it no
longer holds (script gone, already fixed), say why in the report. Stay inside `scripts/ci/` and its `*.test.sh` files.
Do not edit `.github/` (a LOW that needs a workflow change stays open with one sentence why). Scripts must run under
macOS bash 3.2 as well as Linux bash: no `mapfile`, no `${x,,}`, no associative arrays, no `declare -n`.

## How

1. Read `AGENTS.md`. `grep -n "scripts/ci" work/todo.md` for the list. Never guess a name or flag.
2. Each fix gets a case in the script's `*.test.sh` (create one beside it if missing, in the style of the others) that
   fails before the fix. Run `bash scripts/ci/<name>.test.sh` for each script you touch; if a test needs the compiler,
   build it: `cc -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w bootstrap/bayan.c bootstrap/bayan-rt.c -lm -o
   tmp/s0`, then `tmp/s0 build --package src -o tmp/bayan src/driver`.
3. Break-check each fix: undo it (change the file's length), see its test fail, restore with `git checkout --`.
4. Commits: one per script or per coherent group. Conventional prefixes, no AI attribution. Remove each fixed line
   from `work/todo.md` (mark the not-reproducible ones with a short reason), `docs/bayan-progress-log.md` entry. Push
   the branch.

## Report (last message)

Per todo line: fixed (commit sha, test, break-check result), not reproducible (why), or left open (why). Test counts.
