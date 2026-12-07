# Handoff to a cloud session (ccc): spec 027 wave 1 D, Windows stdin reader thread (T105)
Status: open
Release: 0.5.0
Sources: docs/specs/027-concurrency/027-tasks.md (T104, T105), docs/handoffs/2026-12-06-ccc-027-w1c-runtime.md (*Status*:
how T104 was built)

Written 2026-12-07 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/027-w1d-win-stdin-ccc`, cut from `feat/027-effects` at the commit that adds this file (wave 1 C, T104, is merged
there). Two other branches are under review at the same time (`feat/027-w1a-scope-ccc`, `feat/027-w1b-semantics-ccc`);
the scope below keeps you apart from them. Read `AGENTS.md` first, then this file, then
`docs/specs/027-concurrency/027-spec.md` (R11), `027-plan.md` (*Runtime*), `docs/memory-leaks.md`, and the w1c
handoff's *Status* (T104: the read-ahead buffer, the FIFO waiters, the `poll` wait this task mirrors on Windows).

The main session cannot see your screen. It only reads what you push to this branch. Push early and often.

## Outcome wanted

On Windows a stdin read suspends the calling fiber instead of blocking a worker: one reader thread per process, started
lazily on the first suspending stdin read, does the blocking `ReadFile` on the stdin handle, fills T104's read-ahead
buffer and wakes the waiters through the I/O completion port (`PostQueuedCompletionStatus`). T105 ticked in
`027-tasks.md` with its proof, or written up under *Questions* with the conservative option taken.

## Protocol

1. **First push within 15 minutes:** a `docs: ccc started` commit touching *Status* below;
   `git push origin feat/027-w1d-win-stdin-ccc`.
2. **After each step:** commit, update *Status* (done/blocked, what ran and its counts, the break test), push.
3. **Blocked or a spec gap:** write it under *Questions* (the most conservative option you took meanwhile), push, go on.
   Nobody is watching live. Do not invent behaviour the spec does not state.
4. **Finished:** last line of *Status* is `DONE <short sha>`; push. The main session runs Windows, reviews and lands the
   branch. No PR, no merge, no other branch.
5. Follow-up messages from the main session may arrive in this conversation; treat them as instructions from the same
   owner-run session that wrote this file.

## Rules

- Commits: Conventional prefixes, no AI attribution lines, no `Co-Authored-By`.
- **Source and expected files in separate commits.** Expected files come from `BAYAN_UPDATE=1`, never typed. Install
  `scripts/ci/pre-commit.sh` as `.git/hooks/pre-commit` (a two-line wrapper that `cd`s to the top of the work tree and
  runs it); check with `bash scripts/ci/freeze-check.sh` before each push.
- R11: no console-mode change and no non-blocking mode on the stdin handle; the reader thread is the only thing that
  calls `ReadFile` on it. EOF (0 bytes) and `ERROR_BROKEN_PIPE` end the stream for every waiter; other errors reach the
  waiters as the read error T104 already returns.
- The reader thread never blocks process exit: no join at exit, no lock it can hold across `ReadFile` that exit needs.
- One read-ahead buffer (T104's); the thread writes into it under the same lock the POSIX path uses; waiters stay FIFO.
- No `in` parameter modifier in new code (spec §10).
- **Scope (yours):** the `_WIN32` branch of the stdin code in `runtime/bayan-rt.c` (and `bayan-rt.h` if a declaration
  is needed), `src/driver/runtime.byn` (regenerate with `bash scripts/selfhost/gen-driver-files.sh --write`, never
  hand-edit), `runtime/tests/**` (a Windows-only test, `#ifdef _WIN32`, if the thread can be tested through a pipe
  handle without a console), the T105 tick in `027-tasks.md`, one entry in `docs/bayan-progress-log.md`.
- **Not yours:** the POSIX stdin path, `byn_scope_*`, `byn_child_*`, everything under `src/` except the regenerated
  `runtime.byn`. T106–T109 (stdin `readLine(max:)`, two concurrent readers) are wave 2; `run/stdin-two-readers`
  (T107) does not exist yet, so T105's done-when is met by the existing `io-stdin*` cases plus your runtime test, and
  *Status* says T107's half waits.
- Never force-push, delete a branch, or push to `dev`/`main`. Main thread only: no subagents.

## How to build and test

1. `bash scripts/bootstrap-build.sh --out tmp/ccc` builds `tmp/ccc/bayan-stage1`; `export BAYAN_EXE=$PWD/tmp/ccc/bayan-stage1`.
2. You run Linux only. Compile-check the Windows branch with zig:
   `zig cc -target x86_64-windows-gnu -std=c11 -c runtime/bayan-rt.c -o tmp/rt-win.o` (and the same for your Windows
   runtime test). Warnings in code you touched count as failures. The cloud image may lack zig: check
   `command -v zig`; else `pip install ziglang` and use `python3 -m ziglang cc`; if neither works, say so in *Status*.
3. On Linux, after every change: `bash runtime/tests/run.sh` and `tmp/ccc/bayan-stage1 test tests/cases --only 'run/'`
   (the POSIX path must not move).
4. Break test: there is no Windows runner here; describe in *Status* the break you would make and which check should
   fail, and the main session runs it on Windows.
5. In *Status*, list every Windows check as "not run here".

## Status

- 2026-12-07 brief written; waiting for the session to start.
- 2026-12-07 ccc started: reading spec R11, plan *Runtime*, memory-leaks, w1c *Status*.
