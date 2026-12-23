# Lessons for AI agents

Traps past sessions paid for. Rules are in `AGENTS.md`, conventions in `docs/bayan-contributing.md`.

Rules for this file:

- Rule first, then the file, code or error; no story, no date; at most 2 lines per entry.
- The cap in each heading is hard, and the file stays under 6 KB. Section full: merge or drop an entry before adding one.
- Add an entry only for a trap that cost a run or a wrong result and that the code cannot catch. Better, in this order: a check or diagnostic, a comment at the symbol, a line here.
- Do not repeat `AGENTS.md`, `docs/bayan-contributing.md` or a code comment.
- Every release: re-check each entry, drop what a fix or a check made untrue, then update the line below.

Last checked: 0.5.7, dev 8157756386.

## 1. Compiler and generated files (cap 10)

- `bayan check x.byn` compiles every `.byn` in that directory: copy one `diag/` or `run/` case to its own `tmp/<x>/` before probing it.
- Prove safety and backend claims (borrows, evaluation order, by value or by pointer) from the spec text and `bayan build --emit-c`, never from what a probe prints.
- C leaves the evaluation order of call arguments open: two effects in one emitted call need temporaries.
- A `src/` or `runtime/` change needs a regenerated `bootstrap/bayan.c` (or the `Bootstrap-unchanged: <sha>` trailer); a new libc call needs a line in `runtime/libc-uses.txt`.

## 2. Tests, goldens and laws (cap 12)

- A new `run/` case also needs its digest in `tests/cases/emit/run-c.sha256`; one that is missing fails on every OS.
- A golden change to a file frozen in `tests/cases/FREEZE.tsv` needs its `tests/cases/DIVERGENCES.tsv` row in the same landing: `freeze-check.sh` passes without it and only the ddc job fails.
- L043 checks a slice picked by a seed: when it fails on a case the branch never touched, run the same `--seed` on dev before calling it a regression.
- Run `scripts/selfhost/reexport-check.sh` with `BAYAN_EXE` unset: it leaks into the frozen C# run and fails most of it.
- `laws-check.js --run` prints failing laws first and proposed ones last: read the `failing:` lines, never `tail`.
- `tests/windows-known-failures.txt` is strict both ways: a listed test that passes fails CI. Flakes go to `work/todo.md`, never there.
- Judge a `*.test.sh` by its exit code, not by its last lines.

## 3. Hosts and CI (cap 8)

- Windows caps a command line at 32,767 characters: split any argument list that grows with the number of cases.
- `failed to parse archive` from zig is a broken global cache, not a code error: rerun with `ZIG_GLOBAL_CACHE_DIR=<repo>/tmp/zig-global`.
- A job canceled before its first step is usually runner capacity (read its annotation): `gh run rerun <id> --failed`, no code change.
- Release gates count only for the exact `dev` SHA they ran on: land nothing, docs included, between green gates and the cut.

## 4. Branches and workers (cap 6)

- Review a worker branch against `git merge-base dev HEAD`, not live `dev`: newer `dev` edits show up as false deletions.
- A worktree has no copy of the gitignored `tmp/`: give workers absolute paths, or copy the inputs in.
- "Not an ancestor of dev" does not mean unmerged: rebased and split landings change SHAs, so check `git cherry dev <branch>`.
