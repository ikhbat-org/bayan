# Lessons for AI agents

Traps past sessions paid for. Rules: `AGENTS.md`.

File rules:

- Entry: rule first, then file/code/error; no story or date; ≤2 lines.
- Heading caps are hard; file <6 KB. Full section: merge or drop before adding.
- Add only a trap that cost a run or gave a wrong result and code can't catch. Prefer a check/diagnostic, then a comment at the symbol, then here.
- ✗ repeat `AGENTS.md`, `docs/bayan-contributing.md` or a code comment.
- Each release: re-check every entry, drop what a fix/check made untrue, update the next line.

Last checked: 0.5.11, dev 4fa01b70f0.

## 1. Compiler and generated files (cap 10)

- `bayan check x.byn` compiles all `.byn` in its dir: copy a `diag/`/`run/` case alone to `tmp/<x>/` before probing.
- Prove safety/backend claims (borrows, eval order, by value/pointer) from spec text + `bayan build --emit-c`, never probe output.
- C leaves call-argument eval order open: two effects in one emitted call need temporaries.
- `src/`/`runtime/` change → regenerate `bootstrap/bayan.c` (or `Bootstrap-unchanged: <sha>` trailer); new libc call → line in `runtime/libc-uses.txt`.

## 2. Tests, goldens, laws (cap 12)

- New `run/` case needs its digest in `tests/cases/emit/run-c.sha256`, else fails on every OS.
- Golden change to a file in `tests/cases/FREEZE.tsv` needs a `tests/cases/DIVERGENCES.tsv` row in the same landing: `freeze-check.sh` passes w/o it, only the ddc job fails.
- L043 checks a seed-picked slice: fails on a case the branch never touched → run same `--seed` on dev before calling it a regression.
- Run `scripts/selfhost/reexport-check.sh` w/ `BAYAN_EXE` unset: else it leaks into the frozen C# run and fails most of it.
- `laws-check.js --run` prints in law-number order, so a failure can sit far above the end: grep `failing:`, never `tail`.
- `tests/windows-known-failures.txt` is strict both ways (a listed test that passes fails CI). Flakes → `work/todo.md`, never there.
- Judge `*.test.sh` by exit code, not last lines.

## 3. Hosts and CI (cap 8)

- Windows command line ≤32,767 chars: split arg lists that grow w/ case count.
- zig `failed to parse archive` = broken global cache, not code: rerun w/ `ZIG_GLOBAL_CACHE_DIR=<repo>/tmp/zig-global`.
- Job canceled before its first step is usually runner capacity (read annotation): `gh run rerun <id> --failed`, no code change.
- `host_sh`: a `$var` in the quoted command can expand empty on the remote; `rm -rf $c/tmp/*` became `rm -rf /tmp/*`.
- Release gates count only for the exact `dev` SHA run: land nothing (docs too) between green gates and the cut.

## 4. Branches and workers (cap 6)

- Review a worker branch against `git merge-base dev HEAD`, not live `dev` (newer `dev` edits look like deletions).
- Worktrees lack the gitignored `tmp/`: give workers absolute paths or copy inputs in.
- "Not ancestor of dev" ≠ unmerged (rebased/split landings change SHAs): check `git cherry dev <branch>`.
