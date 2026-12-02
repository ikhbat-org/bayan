# 029 — Plan
Spec: ./029-spec.md
Status: draft (N1 decided 2026-12-03)
Release: unscheduled (after spec 020 and the build-cache key task; before spec 027)
Sources: `./029-spec.md`; decision 2026-12-03-015; grounding `tmp/p029/ground.out` (2026-12-03); `src/driver/golden.byn:1381-1393`; `runtime/bayan-rt.c`

## Approach
`bayan test` keeps the golden runner's process model, the only concurrency the 0.x runtime has: `Io.run` waits for
its child (`src/driver/golden.byn:1381`), so N blocks at once means N worker processes that one `sh` starts in the
background and waits for (`goldenWorkersScript`, `golden.byn:1393`). What differs from golden `--jobs`:

- **No slices (R1).** A worker claims block *i* by exclusively creating `claim-<i>` in the run directory and moves to
  *i+1* when the create fails. That is a cross-process counter with no lock and no slice. The runtime has no
  exclusive create today (`Fs` directory creation succeeds when the directory exists, `runtime/bayan-rt.c:3218`), so
  this adds one internal primitive.
- **Results by file (R4, R10).** The worker runs `exe --test <i>` with today's `runTest` (`src/driver/test.byn:992`) and
  writes `result-<i>`: status, duration, captured output and the coverage counters. The driver reads every
  `result-<i>` after `sh` returns and prints them in source order through the existing report code
  (`test.byn:410-507`), so the report is the serial report by construction.
- **Progress (R5).** The `sh` script also starts one foreground watcher (`bayan test --test-watch <dir>`). It polls
  `running-<i>` markers every 100 ms, draws the tty line only when stderr is a terminal, and exits when the script
  writes `finished`. It ignores SIGTTOU before drawing, so a background-group write to the terminal goes through
  under `stty tostop`, and it never reads the terminal.
- **Every block runs through the script.** The script's shape is fixed, so the watcher can run for the whole run
  without blocking it:
  ```sh
  ( for k in 1..N: ( exe --test-worker <dir> <k>; echo $? > done-<k> ) &
    wait
    ( exe --test-worker <dir> serial; echo $? > done-serial )
    : > finished ) &
  exe --test-watch <dir>
  wait
  ```
  The pool, then the `@serial` blocks (R8), then `finished` run in one background subshell; the watcher is the
  foreground job and exits on `finished`; the final `wait` collects the subshell. The serial worker claims only
  `@serial` block indices, one at a time in source order, through the same `runTest` path as a pool worker (block
  timeout, captured output into `result-<i>`, `running-<i>` marker, timed children in their own groups), and as a
  background job its stdin is `/dev/null`. `--jobs 1` is a pool of one worker. `done-<k>` exists whatever way a
  worker ends, and the driver reports a claimed block with no `result-<i>` as failed with the worker's exit status.
- **Normal finish.** After the script returns, the driver ends every group still in `groups` (the interrupt's kill
  pass, without `_exit`), so a test child orphaned by a killed worker, or a background member a test child left
  behind, does not outlive the run.
- **No record, today's loop.** Windows (R3) and `--mutate` (R10) keep today's in-process loop; they open no record
  and install no handler, so an interrupt there behaves as today. Golden-case runs keep their own runner
  (`goldenWorkersScript`) and open no record either. Both are listed under Risks as outside R6 until decided.

The rejected alternative is a non-blocking spawn in the runtime, which would let the driver poll children itself. That
is the general child API spec 027 owns (`scope`/`spawn`), and 029 must not pre-empt it.

**Interrupts (R6).** Non-interactive `sh` starts background jobs with SIGINT ignored (POSIX), and timed test children
run in their own process groups (`bayan-rt.c:4217`, `:4346`). A terminal interrupt therefore reaches neither the
workers nor the children; the driver has to end them itself.
- The driver makes a pipe and places its write end at fixed descriptor 3 (decision 2026-12-03-015) for every
  descendant. **Marked as the record** (R6): the runtime treats descriptor 3 as the record only when both hold:
  - `fstat` shows a FIFO;
  - `BAYAN_TEST_RUN_ID` is set: the runner-owned variable Q1 already delivers to every descendant, so no new
    variable is added.

  A descriptor 3 opened for anything else (`3>file`), or any program outside a `bayan test` run, fails the check:
  nothing is written and the spawn path is unchanged. A FIFO at fd 3 inside a run that is not the record remains
  possible; it gets `+pid`/`-pid` lines, and the case is listed under Risks.
  Within test parts the driver always sets `BAYAN_TEST_RUN_ID`, so its presence never differs between a unit spec
  020 records and the same unit replayed; its value stays unhashed (020 R4) and only presence gates the record.
- **Nested run (Q3):** fixed descriptor 4 is the record the run inherited (its parent run's), and fixed descriptor 5
  the outermost run's. The runtime writes every `+pid`/`-pid` line to each of fd 3, fd 4 and fd 5 that is a valid
  record, in the forked child and the parent alike, so no copying step exists that an interrupt could outrun. At
  start a `bayan test` sets them up:
  - no valid record at fd 3 (a top-level run): `/dev/null` is placed on fd 4 and fd 5, so an unrelated pipe the
    caller left there (a `make` jobserver, a CI wrapper) never receives a line;
  - a valid record at fd 3: fd 5 becomes the inherited fd 5 when that is valid, else the inherited fd 4 when that is
    valid, else the inherited fd 3; then the inherited fd 3 moves to fd 4. Both stay inherited (not `FD_CLOEXEC`).

  Each run then sees the groups of its own descendants down two run levels (fd 3, and fd 4 of its nested run's
  descendants), and the outermost run sees every level (fd 5), as R6 and Q3 ask. From four run levels on, a middle
  run's own interrupt misses groups more than two run levels below it; the outermost interrupt still ends them
  (Risks).
- Descriptor order at driver start: fd 5, then fd 4, then the new pipe at fd 3, then every other descriptor (the run
  lock included, opened `O_CLOEXEC`). Nothing the driver opens can land on fd 3, 4 or 5 and be closed by a later
  `dup2`.
- The driver starts `sh` through `Rt.Internal.runGroup` (`byn_fork_exec` with `setpgid(0, 0)` in the child before
  exec and no timeout; the runtime's untimed path keeps the caller's group because of SIGTTIN/SIGTTOU, and `sh`
  reads no terminal input, its background jobs getting `/dev/null`). Every worker and the watcher inherit that
  group, and the driver records it in `groups` first. The driver stays in its caller's group and never signals that
  group, so an interrupt sent to `bayan test` alone ends nothing outside it.
- When the record descriptor is open, the runtime starts a timed child through `byn_fork_exec` (not `posix_spawnp`).
  After the fork the child writes `+<pid>` to the record, then calls `setpgid`, then execs, so no window exists in
  which a group exists unrecorded. After `waitpid`, the parent writes `-<pid>` only when `kill(-pid, 0)` fails with
  `ESRCH` (the group is empty). A group whose leader exited while members live (`sleep 100 &`) stays recorded, and
  the watcher drops it from `groups` at the first 100 ms poll where `kill(-g, 0)` fails with `ESRCH`. A group id is
  not reused while its group has members, so a recorded live group is never another program's.
- The watcher drains the pipe continuously into `groups`, the set of live groups, so the pipe never fills (a macOS
  pipe holds 64 KiB).
- The driver's SIGINT handler (C, async-signal-safe) runs these steps:
  1. ignore SIGTERM for itself;
  2. `kill(-shgroup, SIGTERM)`, which ends `sh`, the workers and the watcher, and nothing in the caller's group;
  3. read `groups` and send `SIGSTOP` to each (`kill(-g, SIGSTOP)`), so no recorded process starts another group;
  4. drain the pipe and stop each newly read group the same way; repeat until one drain reads nothing (a child
     writes `+pid` before `setpgid`, so a group being created is either read here or not yet able to fork);
  5. `kill(-g, SIGKILL)` and `kill(g, SIGKILL)` for each group read;
  6. `_exit(130)`.
- **Windows:** runs are serial (R3). The driver puts itself in a Job Object with `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`
  at startup of `bayan test`, so every descendant dies with it. No environment variable is used.

## Tech / dependencies
- Bayān self-hosted compiler and C runtime. No new dependency.
- `bootstrap/bayan.c` and `bootstrap/bayan-rt.c` are regenerated for every `src/` or `runtime/` change.
- POSIX `flock`, `open(O_CREAT|O_EXCL)`, `sigaction`, `sysconf(_SC_NPROCESSORS_ONLN)`.
- Windows: `GetActiveProcessorCount`, `LockFileEx`, `CreateJobObject`.

## Changes by area
- **Internal builtins (N1; R2, R6, R7)** — `src/semantics/builtins.byn`: driver-only builtins registered like
  `Env.get` (`t9Make` … `as: .envGet`, `builtins.byn:519-527`), backed by new `byn_*` functions in
  `runtime/bayan-rt.c`:
  - `cpuCount`;
  - `createExclusive`;
  - `lockFile` / `tryLockFile`;
  - `recordOpen` (the pipe at descriptor 3, an inherited record moved to descriptor 4);
  - `runGroup` (start a child in a process group of its own, no timeout);
  - `recordDrain`;
  - `installInterrupt`.

  They live under `Rt.Internal.*`, so they never show in std docs or completion. The `+pid`/`-pid` record writes
  happen inside `byn_fork_exec` and need no builtin, and pipe setup can fold into `installInterrupt` at the task
  level. Gate (N1, decided):
  - a new `src/package.byn` names the package `bayan`;
  - semantics refuses an `Rt.Internal.*` call in any other package with a new BYN diagnostic (a `diag/` case);
  - `bayan new` refuses the name `bayan`; the registry refusal is deferred until a registry publish check exists
    (T2b, `work/todo.md`).

  First task: check that `--package src` reads `src/package.byn`, and that every build of `src` picks it up
  (bootstrap, CI, the `bootstrap/bayan.c` regen). This guards against misuse; it is not a sandbox.
- **Worker pool (R1, R2, R4, R10)** — `src/driver/test.byn`:
  - Lift the refusal at `:268-271`.
  - Default `--jobs` is `min(cpuCount, 8)` for test blocks; golden keeps 4 (`:586`).
  - Add the `--test-worker <dir> <k>` and `--test-watch <dir>` modes beside `--golden-worker` (`:247`).
  - Add the script text and the result-file reader.
  - `--json`, `--changed`, `--only` and the coverage merge (`mergeCounters`, `:678`) run on the collected results
    unchanged.
  - Help text names both defaults (R2).
- **Progress (R5)** — `src/driver/progress.byn:101-103`: the line lists every running block, cut to the terminal
  width.
- **Interrupt record (R6)** — `runtime/bayan-rt.c`:
  - `byn_io_run_with` (`:4247`) takes the fork path when the record is open;
  - the fork child writes `+pid` (`:4191-4240`);
  - the parent writes `-pid` after `waitpid`;
  - the handler is built only on request, so other programs are unchanged.
- **Windows (R3, R6)** — `test.byn`: warn on an explicit `--jobs` greater than 1 and run serially. Runtime: a Job
  Object at `installInterrupt`.
- **`@serial` (R8)** — the parser already reads any `@attr because "…"` (`src/parser/decls.byn:299-376`). This change
  validates `serial` on test blocks only (a new `diag/` case for misuse), carries the flag into the block table, and
  has the driver run those blocks after the pool.
- **`Test.tempDir()` (R7)**:
  - New builtin reading `BAYAN_TEST_RUN_ID` and the block index. It creates `tmp/test-<runid>-<n>/` on the first call.
  - `Env.get` returns absent for `BAYAN_TEST_RUN_ID` (`byn_env_get`, `bayan-rt.c:3007`).
  - The driver sets the variable, overwriting any caller value. Before it creates anything else under `tmp/`, it
    takes `flock` on `tmp/test-<runid>.lock` and holds it for the whole run, removes the directory of a passing block, and before starting removes kept directories whose lock it
    can take.
  - On Windows, or on a filesystem where the lock cannot be taken or does not hold (WSL drvfs, checked with `statfs`),
    it removes nothing of another run's (Q4).
  - Golden normalization `{tmp}` goes in `golden.byn`'s output filter.
- **std tests (R9)** — `lib/std/fs/fs.test.byn` (`tmp/fs-copy-self`, `fs-copy-time`, `fs-times`, `fs-size`,
  `fs-real`) and `lib/std/fs/glob.test.byn` (`tmp/glob-test`, `glob-locked`, `glob-loop`, `glob-cross`) move to
  `Test.tempDir()`; `@serial` goes only where a fixed path is the point of the test.
- **Diff (R11–R18)** — the emitter's power-assert lowering (`src/emitter/lowerassert.byn:153-351`) passes the two side
  values and their source text to a new `powerAssertDiff`, beside `powerAssertDiagram` in
  `src/emitter/powerassert.byn:138`:
  - Myers line diff with a bounded edit distance: past the bound (D > 1,000 edits) the remaining region is emitted
    as one replaced block (every left line `-`, every right line `+`), so the diff stays linear in size and no longer
    minimal. N in `… N more lines` is exact for the diff produced (R16): the diff is built whole (each side is at most
    128 KiB after R17), then printed up to 40 lines, and N is its remaining line count.
  - Head/tail cut at 128 KiB (R17), with the second note form when both ends agree ("the difference lies in the
    omitted middle").
  - Escapes for `\r`, tab and trailing spaces (R14).
  - Caret by display column, or the column text when a right-to-left character is present (R15).
  - Maps sorted by printed key (R13); keys with equal printed forms keep the left map's order, then the right's.
  - R18 is the default branch: when R11 does not hold, no diff call is emitted.
- **Docs** — `docs/bayan-spec.md` §20 and §21.2 per the spec's *Spec changes*; `work/tasklist.md` T6.

## Data / interfaces
- Run dir `tmp/test-<runid>/` holds `cases` (one block index and name per line), `claim-<i>`, `running-<i>`,
  `result-<i>` (`status\tms\toutbytes\n`, then exactly `outbytes` bytes of output, then the counters; a length prefix,
  so output holding NUL bytes parses the same), `done-<k>`, `finished` and `groups`.
- Record pipe line format: `+<pid>\n` / `-<pid>\n`, each one write under `PIPE_BUF`, so writes are atomic.
- `BAYAN_TEST_RUN_ID` is a decimal string: the driver pid and its start time in ms.

## Risks & mitigations
- **Signal handler correctness** (security-adjacent: it kills process groups). It kills only pids read from its own
  record, and a `-pid` entry removes a reaped group, so a reused pid is not killed. Unit test plus the R6 acceptance
  run with nested timed children on macOS and Linux.
- **The fork path when the record is open** changes how timed children start inside `bayan test` only. `run/` cases
  cover timeout and kill on both paths.
- **Pipe overflow**: the watcher drains the pipe. Record writes block, so no record is ever dropped. The watcher is
  the `sh` script's foreground job. If it exits before `finished` exists, the script sends SIGKILL to its own
  group (workers included), then the driver reads every group left in the pipe and in `groups`, ends them as the
  interrupt path does, and reports the run as failed (`test: the progress watcher stopped early`). A worker blocked on
  a full pipe is ended by that kill, so the run cannot hang, and no recorded group outlives it.
- **Outside R6 until decided** (`work/todo.md`): an interrupt during `--mutate` or a golden-case run behaves as
  today (no record, no handler), and a group whose id is reused within one 100 ms poll after it empties could be
  signalled by the handler, and at four or more nested run levels a middle run's own interrupt misses groups more
  than two run levels below it (the outermost interrupt ends them).
- **A FIFO at fd 3 that is not the record**, inside a run: it receives `+pid`/`-pid` lines. This is accepted: inside
  a run, fd 3 belongs to the runner, and a test that opens its own FIFO there gets lines it did not ask for, not lost
  data.
- **drvfs lock detection**: when `statfs` is unknown, treat the lock as not holding (Q4, conservative).
- **Memory** (`docs/memory-leaks.md`): result files are read one at a time, and a block's captured output keeps
  today's cap.
- **Bootstrap**: every `src/` or `runtime/` commit regenerates `bootstrap/`. Compiler source and goldens go in separate
  commits.

## Coverage check
| R | Section |
|---|---|
| R1 | Worker pool, claim counter |
| R2 | Internal builtins (`cpuCount`), worker pool defaults, help text |
| R3 | Windows |
| R4 | Results by file, source-order print |
| R5 | Progress |
| R6 | Interrupt record, Windows Job Object |
| R7 | `Test.tempDir()`, lock, `{tmp}` |
| R8 | `@serial` |
| R9 | std tests |
| R10 | Worker pool (statuses, `--changed`, `--only`, `--json`, coverage merge); `--mutate` serial |
| R11–R18 | Diff |

All requirements are covered.

Law candidates:
- the report of a `--jobs N` run equals the report of a `--jobs 1` run, durations masked (R4): a property test with a
  seeded set of outcomes;
- the diff line bound (R16, R17): a property test over random value pairs;
- unique temp dirs (R7): an invariant over concurrent claims.

## Decisions
- **N1 (decided 2026-12-03):** R2 and R6 say the driver reaches its new runtime functions "through an `extern` in
  `src/driver`, as `src/driver/runtime.byn` reaches the runtime today". No such mechanism exists:
  - `extern c` is parsed and type-checked but never lowered by the emitter;
  - `src/driver/runtime.byn` is generated C text, not an extern;
  - spec §18 marks FFI "not in 0.4".

  Options:
  - **(a) driver-only builtins** in `builtins.byn`, gated to the compiler package. Small, conservative. The spec text
    changes from "extern" to "driver-only builtin".
  - **(b) lower `extern c` first.** This brings an unscheduled 0.4 feature forward (`unsafe`, `cstr`, linking) ahead
    of 029.

  Dispatcher's pick: (a).
  **Decided (owner 2026-12-03): (a)**, after independent reviews by Neon and Opus both picked it. Gate: the
  package name `bayan` in a new `src/package.byn`, reserved. Rejected: a path gate (tied to the folder layout)
  and an undocumented compiler flag (CLI surface anyone can pass). Flips if `extern c` lowering is scheduled before
  029 lands, or if code outside the driver needs these functions (then they are public API and belong to 027 or an
  `Os` module).
