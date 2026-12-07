# Handoff to a cloud session (ccc): spec 027 wave 1 D, Windows stdin reader thread (T105)
Status: open
Release: unscheduled (planned for 0.5.0)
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
- T105 runtime done (48fbd838e, regen 1d4cdb27c). `_WIN32` stdin in `runtime/bayan-rt.c`: one reader thread per
  process (`byn_stdin_thread`), started by the first suspending stdin read (`byn_stdin_win_start`; 64 KiB stack
  reservation, never joined, its handle closed at once). It reads only when asked (state IDLE → READING → DONE under
  an `SRWLOCK`, never held across `ReadFile`), at most `min(want, 64 KiB)` into its own buffer, then posts
  `BYN_LOOP_KEY_STDIN` to the completion port. The worker (dispatch, or a blocking reader) moves the bytes into
  T104's `byn_stdin_ahead` and wakes the one parked reader (`BYN_PARK_STDIN`; FIFO stays T104's acquire queue).
  0 bytes or `ERROR_BROKEN_PIPE`: stdin ends for every later read and the thread returns (buffer freed); another
  error fails the waiting read through `byn_win_error`. A fiber canceled while the read is in flight leaves the wait
  at once; the read's bytes land in the read-ahead for the next reader. Once the thread runs, every stdin read
  (`readLine`, the chunk read, `read(to:)`, `readAll`/`readAllBytes`) goes through it, so it is the only `ReadFile`
  caller; before that, blocking reads are the old `_read`/`fread`. No console-mode change. Loop hooks (T28 code, one
  line each): `byn_loop_busy` counts the parked stdin reader, `byn_loop_dispatch` routes the new key.
- Checks run here (Linux): `zig cc -target x86_64-windows-gnu -std=c11 -Wall -Wextra -c runtime/bayan-rt.c` 0
  warnings; same for `runtime/tests/stdin-read-win.c`, and it links to an `.exe`. `runtime/tests/run.sh` 34 ok, 0
  failed, 16 skipped (POSIX unchanged; `stdin-read.c` passes). Stage1 rebuilt with this runtime: `run/` 423 passed,
  3 pending. `gen-driver-files.sh --check` clean; `freeze-check` ok.
- New `runtime/tests/stdin-read-win.c` (run.sh, Windows only; expected text written from the design, **not run
  here**): (a) a line read parks while the thread reads and a writer fiber runs; prompt flushed first; C before D
  (FIFO); a queued waiter canceled; (b) a read canceled in flight, then `late\n` written: the next reader gets it;
  (c) blocking line read and `read(to:)` through the thread; (d) `readAllBytes` to the end, then two line readers and
  a chunk reader all see the end; (e) a child of the driver exits from `main` while its reader thread sits in
  `ReadFile` on a pipe nobody writes.
- Windows checks, **all not run here**: `bash runtime/tests/run.sh` (`stdin-read-win.c`, `fiber-iocp.c`),
  `bayan test tests/cases --only 'run/io-stdin'` and the full `run/` on `windows-latest`.
- Break tests for the main session (Windows): (1) in `byn_stdin_win_wait`, drop the `sched` branch so a fiber blocks
  on the condition variable: `stdin-read-win.c` hangs in (a) (the writer fiber never runs) and the watchdog prints
  `timeout`; (2) in `byn_stdin_win_collect`, drop the `got` bytes when `byn_stdin_win.waiter` is NULL (the
  canceled read's bytes): (b) loses `late` and hangs until the watchdog's `timeout`, no `Y:[late]`; (3) remove `|| byn_stdin_win_busy()` from `byn_loop_busy`: (a)'s run ends
  with L parked (`L:` result empty, mismatch); (4) make the thread `WaitForSingleObject` a never-signaled event
  before returning: (e) still prints `exit exited` (exit does not join it) — a break that should NOT fail.
- Not ticked: T105's done-when names `windows-latest` and `run/stdin-two-readers` (T107, wave 2): that half waits.
  The main session ticks T105 after the Windows run.
- 2026-12-07 rv-027-w1d fix round 1:
  - Item 1 (`byn_stdin_win_cancel`, `byn_stdin_thread`, `byn_stdin_unpark`, `byn_stdin_release`): kept the reader thread's
    handle (`byn_stdin_win.thread`, still never joined or waited on at exit; closed when `end` is set). When the waiting
    fiber is canceled and no other waiter is queued (`!byn_stdin_head`, or `!next` in `byn_stdin_release`),
    `byn_stdin_win_cancel()` sets `cancel = true` under the lock and calls `CancelSynchronousIo(byn_stdin_win.thread)`
    (retrying briefly on `ERROR_NOT_FOUND` for the narrow window before `ReadFile`). `ERROR_OPERATION_ABORTED` returns the
    thread to `IDLE` with no bytes taken, no error, and no EOF, and posts `BYN_LOOP_KEY_STDIN`; bytes that arrived before
    the cancel took effect still go to `byn_stdin_ahead`.
  - Item 2 (`byn_win_spawn` + `stdin-read-win.c` part (f)): added the one-liner `if (npipes == 2) byn_stdin_win_cancel();`
    before `CreateProcessW` (recorded as Q-D4 below) and added part (f) to `stdin-read-win.c` (one fiber parked on stdin
    line read; second fiber spawns `self inherit` via `byn_io_run` which calls `GetFileType(GetStdHandle(STD_INPUT_HANDLE))`
    and exits 0 within 5 s, then writes `after\n` so the parked read completes).
  - Item 3 (`byn_stdin_win_start`): `_get_osfhandle(0)` returning `-1` (`INVALID_HANDLE_VALUE`), `-2`
    (`_NO_CONSOLE_FILENO`), or `0` (`NULL`) takes the refusal path without starting the thread.
  - Item 4 (`byn_stdin_ahead` comment): updated bound to largest line `max` + 2 or one chunk/thread read of at most 64 KiB,
    whichever is larger.
  - Item 5 (`stdin-read-win.c` part (c)): runs a canceled read immediately before the blocking line read and `read(to:)`,
    so a second `ReadFile` caller would contend with the reader thread.
  - Checks run here (macOS): `zig cc -target x86_64-windows-gnu -std=c11 -Wall -Wextra -c runtime/bayan-rt.c` 0 warnings;
    same compile and link for `runtime/tests/stdin-read-win.c` 0 warnings; `bash runtime/tests/run.sh` 45 ok, 0 failed,
    5 skipped (POSIX unchanged, `stdin-read.c` ok); `bash scripts/selfhost/gen-driver-files.sh --check` clean.
  - Windows checks, **all not run here**: `bash runtime/tests/run.sh` (`stdin-read-win.c`), `io-stdin*` and `run/`.
  - Expected output of `stdin-read-win.c` parts (a)-(f):
    - (a) `sched L:[one] L:[e] L:[four] C:0:[two/] D:0:[thre] Q:canceled order C D prompt:[prompt] parked:1`
    - (b) `cancel X:canceled unconsumed:5 Y:[late]`
    - (c) `blocking b1:[blk] some:0:[r] all:0:[esttail]` (includes (d)'s `all`)
    - (d) `end E1:null E2:null E3:0:[]`
    - (e) `exit exited`
    - (f) `f:child exited F:[after]`
    - final line: `ok`
  - Break tests for items 1 and 2 (Windows):
    - Item 1 break: remove the `CancelSynchronousIo` call in `byn_stdin_win_cancel()` (or skip calling
      `byn_stdin_win_cancel()` in `byn_stdin_unpark`/`byn_stdin_release`). Part (b)'s un-canceled `ReadFile` consumes
      `"late\n"` as soon as it is written, so `PeekNamedPipe` reports `unconsumed:0` instead of `unconsumed:5` and fails
      `stdin-read-win.c`.
    - Item 2 break: remove `if (npipes == 2) byn_stdin_win_cancel();` before `CreateProcessW` in `byn_win_spawn`. In
      part (f), the child inheriting the synchronous stdin pipe blocks in `GetFileType(GetStdHandle(STD_INPUT_HANDLE))`
      while the reader thread holds the file object lock in `ReadFile`, so `byn_io_run` hangs until the test's 20 s
      watchdog prints `timeout` and exits 2.
- DONE 7db3df88f

## Questions

- Q-D1 "the thread writes into [the read-ahead] under the same lock the POSIX path uses": the POSIX path has no lock
  (one worker touches `byn_stdin_ahead`, unlocked, in drain and the line read). Taken (conservative): the thread
  writes only its own buffer; the worker copies it into the read-ahead on the packet, so the read-ahead stays
  worker-only and no POSIX code gains a lock. The `SRWLOCK` guards only the request state.
- Q-D2 Sticky end: per the brief, 0 bytes ends stdin for every later read. On a console a `Ctrl-Z` line gives 0
  bytes, so after it no fiber read sees more input; POSIX clears its end per call (a terminal's `Ctrl-D` ends one
  read). Taken: the brief's sticky end. Say if the console should match POSIX.
- Q-D3 Risk to check on Windows: with a synchronous handle, another call on the same file object (`GetFileType`,
  `NtQueryInformationFile`) can block while the thread sits in `ReadFile`. `byn_loop_associate` would do that if
  anything waited on fd 0 through `byn_sched_wait_fd`; nothing in the runtime does today. Children started with our
  stdin (`GetStdHandle`, line ~4182) only inherit the handle.
- Q-D4 Child inheriting stdin under `Io.run` (`byn_win_spawn`, `npipes == 2`): added the one-liner
  `if (npipes == 2) byn_stdin_win_cancel();` before `CreateProcessW` to abort any in-flight `ReadFile` on the reader
  thread before the child starts. Effect on a parked parent reader: if bytes arrived before the cancel took effect, they
  stay in `byn_stdin_ahead` (no byte is lost); otherwise `ERROR_OPERATION_ABORTED` returns the thread to `IDLE` and
  posts `BYN_LOOP_KEY_STDIN`. While the child runs, the reader thread does not hold the synchronous handle lock (so
  `GetFileType` in the child cannot hang) and does not race with the child for stdin bytes. Once `Io.run` returns, the
  parked parent reader wakes on the posted packet and restarts `ReadFile` transparently with no error and no EOF.
  This holds only because `byn_win_spawn` blocks the worker thread in `WaitForSingleObject(pi.hProcess, …)` until the
  child exits, so no `BYN_LOOP_KEY_STDIN` packet is dispatched (and no read re-armed) while the child runs. A future
  non-blocking `Io.run` (parking in `BYN_PARK_CHILD` like `Io.start`) would re-arm `ReadFile` during the child and must
  hold off stdin reads until the child exits. `Io.start` always makes three pipes and never inherits stdin.
