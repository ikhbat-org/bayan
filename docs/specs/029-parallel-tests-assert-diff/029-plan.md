# 029 — Plan
Spec: ./029-spec.md
Status: draft (N1 decided 2026-12-03)
Release: unscheduled (after spec 020 and the build-cache key task; before spec 027)
Sources: `./029-spec.md`; decisions 2026-12-03-015 and 2026-12-03-016; grounding `tmp/p029/ground.out` (2026-12-03); `src/driver/golden.byn:1381-1393`; `runtime/bayan-rt.c`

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
  [ -e finished ] || kill -TERM 0
  wait
  ```
  The pool, then the `@serial` blocks (R8), then `finished` run in one background subshell; the watcher is the
  foreground job and exits on `finished`; if it exits before `finished` exists, `kill -TERM 0` ends the script's
  group (the workers forward to their children) and the driver reports the run as failed; the final `wait` collects
  the subshell. The serial worker claims only
  `@serial` block indices, one at a time in source order, through the same `runTest` path as a pool worker (block
  timeout, captured output into `result-<i>`, `running-<i>` marker, timed children in their own groups), and as a
  background job its stdin is `/dev/null`. `--jobs 1` is a pool of one worker. `done-<k>` exists whatever way a
  worker ends, and the driver reports a claimed block with no `result-<i>` as failed with the worker's exit status.
- **Windows and `--mutate`** (R3, R10) keep today's in-process loop. Golden-case runs keep their own runner
  (`goldenWorkersScript`). Both are covered by R6 through the runtime (below), not through the test driver.

The rejected alternative is a non-blocking spawn in the runtime, which would let the driver poll children itself. That
is the general child API spec 027 owns (`scope`/`spawn`), and 029 must not pre-empt it.

**Interrupts (R6, decision 2026-12-03-016).** Non-interactive `sh` starts background jobs with SIGINT and SIGQUIT
ignored (POSIX), and timed children run in their own process groups (`bayan-rt.c:4217`, `:4346`). A terminal
interrupt therefore reaches neither the workers nor the children. Whoever creates a group stops it:
- **Signals.** SIGINT, SIGTERM, SIGHUP and SIGQUIT are forwarded ("the forwarded signals" below). SIGTSTP is not:
  `^Z` stops the driver alone (Risks).
- **The list.** The runtime keeps a fixed-size static array of the process groups this process created (timed
  children and `runGroup` children), each `{ group, runGroup flag, reaped flag }`. The forwarded signals are blocked
  (`sigprocmask`) from before `fork`/`posix_spawnp` until the entry is written, so no signal finds the child started
  and unlisted. The child does not keep that mask: the fork child restores the caller's mask before exec, and the spawn
  path passes it with `POSIX_SPAWN_SETSIGMASK`. The entry is removed on every return path of `byn_io_run_with`, with
  the signals blocked again: on the timed path the block covers the `waitpid(WNOHANG)` that reaps (`:4448`) and the
  removal together, so no signal sees an entry whose leader is reaped and whose id may be free; the untimed
  `runGroup` path first waits with `waitid(P_PID, pid, …, WEXITED | WNOWAIT)` (the leader stays a zombie and keeps
  the id), then blocks the signals, removes the entry and reaps. The entry is also removed when the timeout loop gives up on an unkillable child (`:4415`,
  `:4458`) or `waitpid` fails (`BYN_WAIT_FAILED`), so a stale entry never fills the array. The array is sized for the
  runtime's one child at a time plus `runGroup` (0.x has no concurrency, `golden.byn:1380`); a full array refuses the
  spawn.
- **The handler** (C; calls only `kill`, `waitpid`, `nanosleep`, `sigaction`, `sigprocmask`, `sigpending`, `raise`, all
  async-signal-safe), installed with every forwarded signal in `sa_mask`, at the first entry added, and only for a
  signal whose disposition at that moment is not `SIG_IGN` (an inherited ignore stays):
  1. for each entry, `kill(-g, sig)`, or `kill(-g, SIGTERM)` for a `runGroup` entry (its workers ignore SIGINT and
     SIGQUIT);
  2. every 10 ms, `waitpid(leader, WNOHANG)` each entry not yet reaped (`ECHILD` counts as reaped: the main path
     reaped it just before the signal), and `kill(-g, 0)` each reaped one; an entry is done when its leader is reaped
     and `kill(-g, 0)` fails with `ESRCH`. Reaping in the handler cannot race the main thread: the handler never
     returns;
  3. when the grace ends (`max(150 ms, 1500 ms − 250 ms × depth)` for depths 0–5; depth 6 has no grace, decision 2026-12-03-017), or at once when `sigpending` shows another forwarded signal (a supervisor's
     SIGINT then SIGTERM), `kill(-g, SIGKILL)` each entry not done, then poll as in step 2 for at most 100 ms more; no wait in the handler blocks;
  4. restore `SIG_DFL` for `sig`, unblock it, `raise(sig)`.

  With an empty list the handler goes straight to step 4, so a program whose timed child has finished behaves as
  today. Probes and the SIGKILL go only to groups the handler has just seen non-empty, so a reused group id is not
  signalled in the normal course.
- **Linux parent death.** On Linux a timed child is always started through `byn_fork_exec` (`posix_spawnp` cannot
  set it). `byn_fork_exec` skips `chdir` when no directory is given (it calls `chdir(dir)` unconditionally today,
  `:4217`); it already resolves the program with `byn_resolve_program`, the search `posix_spawnp` does (`:4116`).
  The child calls `prctl(PR_SET_PDEATHSIG, SIGKILL)`, then checks `getppid()` against the parent pid read before
  the fork and `_exit(127)` when they differ (the parent died before the `prctl`), then `setpgid`, then execs. This
  ends the leader only: other members of its group, and a set-user-ID leader (the setting is cleared on exec), are
  not. macOS has no equivalent (Risks).
- **Worker `sh`.** The test driver, the golden runner (`golden.byn:1628`) and `--mutate`'s external workers
  (`mutate.byn`, `t13Workers`) start `sh` through `Rt.Internal.runGroup` instead of `Io.run`: `byn_fork_exec` with
  `setpgid(0, 0)` in the child before exec, no timeout, and an entry flagged `runGroup`. The runtime's untimed path
  keeps the caller's group because of SIGTTIN/SIGTTOU; `sh` reads no terminal input, its background jobs getting
  `/dev/null`. Every worker and the watcher inherit that group. The driver stays in its caller's group and never
  signals that group, so an interrupt sent to `bayan test` alone ends nothing outside it.
- **The chain.** A terminal SIGINT reaches the driver (and anything else in the caller's foreground group). The
  driver sends SIGTERM to the `sh` group: `sh` and the watcher end by it; each worker (SIGINT ignored, SIGTERM not)
  forwards SIGTERM to its test child's group, and so on down. A nested `bayan test` in a test child is one more level
  of the same (Q3).
- **Windows:** runs are serial (R3). The runtime already puts each timed child in a Job Object of its own with
  `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`, created suspended and resumed after assignment (`bayan-rt.c:3936-3990`,
  closed at `:4079`), so the child and everything it starts die when the run ends or the parent exits. 029 adds no
  Windows mechanism; T6 checks it. No environment variable is used.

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
  - `runGroup` (start a child in a process group of its own, no timeout, listed for forwarding).

  They live under `Rt.Internal.*`, so they never show in std docs or completion. Forwarding itself (the list and the
  handler) lives inside the runtime's spawn path and needs no builtin. Gate (N1, decided):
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
- **Interrupt forwarding (R6)** — `runtime/bayan-rt.c`:
  - the group list: blocked from before the start until the entry is written, the child's mask restored (fork path)
    or passed with `POSIX_SPAWN_SETSIGMASK` (spawn path), removal on every return path of `byn_io_run_with`
    (`:4247`), the unreaped-timeout and `BYN_WAIT_FAILED` exits included;
  - the handler for SIGINT, SIGTERM, SIGHUP and SIGQUIT, installed at the first entry unless the signal is ignored;
  - `byn_fork_exec` (`:4191-4240`): `chdir` only when a directory is given;
  - Linux: timed children always take the fork path, with `PR_SET_PDEATHSIG` and the `getppid` check.
- **Worker `sh` in its own group (R6)** — `src/driver/test.byn` (new script), `src/driver/golden.byn:1628` and
  `src/driver/mutate.byn` (`t13Workers`): start `sh` through `Rt.Internal.runGroup` instead of `Io.run`.
- **Windows (R3, R6)** — `test.byn`: warn on an explicit `--jobs` greater than 1 and run serially. Runtime: none;
  the Job Object per timed child exists (`bayan-rt.c:3936-3990`).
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
- **Diff (R11–R18)** — the two sides are runtime values, so the diff runs in the compiled program, not in the
  compiler (wp1 coder's finding, 2026-12-04, `feat/029-t15-wp1` 13a1e1e89). Three parts:
  - **Lowering** (`src/emitter/lowerassert.byn:153-351`, `powerassert.byn`): decides R11/R18 at compile time and
    passes the two source labels; emits nothing new when R11 does not hold.
  - **Printing** (`src/emitter/cprint/`): a new `T5LWrite` part prints each side to a heap string, one element or
    field per line for lists, maps and structs (R13), and calls the runtime diff; the panic sink takes a heap message
    instead of the 1024-byte stack buffer (`cprint/func.byn:713`).
  - **Runtime** (`runtime/bayan-rt.c`): `byn_assert_diff(left, right, left_label, right_label)` returns a heap string
    holding the header, the diff and the notes below, freed after the panic message is written:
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
  so output holding NUL bytes parses the same), `done-<k>` and `finished`.
- Group list (per process, not shared): a static array of `{ pid_t group; bool runGroup; bool reaped; }`; no file,
  pipe, descriptor or environment variable carries group ids (decision 2026-12-03-016).
- `BAYAN_TEST_RUN_ID` is a decimal string: the driver pid and its start time in ms.

## Risks & mitigations
- **Signal handler correctness** (security-adjacent: it kills process groups). It signals only groups this process
  created; a leader not yet reaped keeps its id from reuse, and after reaping the handler sends only `kill(-g, 0)`
  probes and the post-grace SIGKILL to a group it has just seen non-empty, so a reused id is not signalled in the
  normal course. Runtime C tests (forward, grace kill, inherited ignore, empty list) plus the R6 acceptance run
  with nested timed children on macOS and Linux.
- **Behaviour change for every program** (decision 2026-12-03-016): a Bayān program with a timed child running now
  ends that child on SIGINT, SIGTERM, SIGHUP or SIGQUIT and exits by the signal; before, the child kept running. A
  forwarded SIGQUIT makes a timed child with the default action dump core (a `core` file in its working directory
  where `ulimit -c` allows), which may take longer than the grace. `run/` cases cover it,
  and the progress log names it.
- **Linux fork path** for every timed child: `run/` cases cover timeout and kill on both paths; the runtime C tests
  run on Linux (VM) and macOS.
- **Watcher early exit**: the script's `kill -TERM 0` step (Approach); the driver reports the run as failed
  (`test: the progress watcher stopped early`).
- **Worker `sh` leaves the foreground group**: signals the terminal sends to the foreground group and the runtime
  does not forward no longer reach the workers. `^Z` (SIGTSTP) stops the driver while workers run on until it is
  resumed; a descendant that opens `/dev/tty` or calls `tcsetattr` (a `--mutate --run` command, `sudo`) gets
  SIGTTIN/SIGTTOU and stops, and the run waits until interrupted. Test and mutation commands must not use the
  terminal; the progress log names it.
- **Pool children start with SIGINT and SIGQUIT ignored**, as background jobs of `sh` (golden workers' children
  already do today); on Windows and in the pre-029 serial loop they did not. A test that relies on receiving SIGINT
  behaves differently in a pool run, and such a child does not forward SIGINT (decision 016 item 3); SIGTERM still
  reaches it.
- **Outside R6** (decision 2026-12-03-016): on macOS, a parent killed with SIGKILL (a worker killed by OOM) leaves
  its timed children running until their timeouts, and on Linux it leaves their non-leader group members; a process
  left in a group after its leader was reaped in the normal course; a non-Bayān child that leaves its group.
- **Grace across levels** (N2, resolved by decision 2026-12-03-017; past 6 Bayān levels, or when load eats the 250 ms margin per level, the old race returns): every level counts its grace from its own receipt, and a child level receives
  the signal a few ms after its parent, so the parent's SIGKILL reaches a forwarding child before that child sends
  its own SIGKILL. A process two or more levels down that ignores SIGTERM then survives the SIGKILL pass.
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
| R6 | Interrupt forwarding, worker `sh` in its own group, Windows Job Object |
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
- **N2 (resolved 2026-12-03, decision 2026-12-03-017): the grace across levels.** Found by the review of decision 016. Each level SIGKILLs the
  groups it created when its grace ends, and a parent's grace ends a few ms before its child's, because the child
  received the signal later. So the parent kills a forwarding child before that child kills a process below it that
  ignores SIGTERM (`sh -c 'trap "" TERM; sleep 100'` started by a test child's own timed child). On macOS that
  process runs on; on Linux a leader dies by `PR_SET_PDEATHSIG`, other group members run on.

  Options:
  - **(a) One fixed grace (1 s) everywhere; record the limit.** A process that honours SIGTERM ends at any depth
    within R6's 2 s; one that ignores it is ended only when it is a direct child's group member or, on Linux, a
    leader. Smallest.
  - **(b) Grace shrinks with depth, depth read from the process tree.** At the first spawn the runtime counts its
    own ancestors (Linux `/proc/<pid>/stat`, macOS `sysctl` `KERN_PROC_PID`), and its grace is
    `max(200 ms, 1800 ms - 100 ms x ancestors)`. A child always has one ancestor more than its parent, so the deeper
    level always kills first, with no pipe, descriptor or variable. Costs: one walk per process, a 100 ms margin per
    level that heavy load could eat, and past about 16 levels every grace is the 200 ms floor again.
  - **(c) Return to the record (decision 015 item 4).** One process sees every group and stops them all first; it
    brings back the run-kind, reuse and depth limits 016 removed.

  Owner (2026-12-03): (b), with the depth handed down by the runtime in `BAYAN_INTERRUPT_DEPTH` (clamped 0–6; a
  missing or bad value is 0) instead of read from the process tree. Decision 2026-12-03-017.
