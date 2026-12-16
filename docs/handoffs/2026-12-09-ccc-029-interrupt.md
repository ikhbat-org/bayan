# Handoff to a cloud session (ccc): spec 029, interrupt forwarding (T5, T6, T9)
Status: open (T5, T6, T9 built; macOS and wp1 runs owed)
Release: unscheduled (merges into `dev` after 0.5.0 ships)
Sources: docs/specs/029-parallel-tests-assert-diff/029-tasks.md (T5, T6, T9), 029-spec.md (R6), 029-plan.md
(*Changes by area*: **Interrupt forwarding (R6)**, **Worker `sh` in its own group (R6)**, **Windows (R3, R6)**;
*Risks & mitigations*; *Decisions*, including 2026-12-03-016 and 2026-12-03-017)

Written 2026-12-09 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/029-interrupt-ccc`, cut from `dev`. Read `AGENTS.md` first, then this file, then the three sources above whole.

The main session cannot see your screen. It only reads what you push to this branch. Push early and often.

## Gate and parallel sessions

The owner decided on 2026-12-09 to run more work on ccc while 0.5.0 is cut. This branch merges into `dev` only after
0.5.0 has shipped. Other sessions run at the same time: spec 027 phase 2 waves 1–3 (`runtime/` worker threads,
`src/semantics/`, docs) and spec 029's diff work (`feat/029-assert-diff-ccc`: a new `byn_assert_diff` block in
`runtime/bayan-rt.c`, `src/emitter/`). Keep your runtime changes to the spawn/wait path and the new handler, and
stay out of `src/emitter/` except the lowering `Rt.Internal.runGroup` needs.

## Tasks, in order

Read each task line in 029-tasks.md whole; it is the acceptance.

1. T5 group list and forwarding handler, depth clamp, `PR_SET_PDEATHSIG`, the `result-cache` depth hashing; the
   runtime C tests the task lists, on Linux. macOS cannot run here: write the tests so they also build on macOS, and
   say in *Status* that the macOS run is owed (the main session runs it).
2. T6 `Rt.Internal.runGroup` (builtin, runtime, lowering) and its C test and `run/` case. The Windows half (Job
   Object check on wp1) cannot run here: write the Windows test, mark it owed in *Status*, and change no other
   Windows runtime code.
3. T9 interrupt wiring in the test driver, the golden runner and `--mutate`; the R6 acceptance run on Linux.

## Rules

- Port the plan and the decisions; do not invent. Where they are silent, take the most conservative reading and
  record it under *Questions*.
- Source and expected outputs never share a commit: compiler/runtime change in one commit, new or re-recorded
  `tests/cases/` files in the next. Expected lines come from running the built compiler, never typed by hand.
- After a `runtime/` change, regenerate `src/driver/runtime.byn` (`scripts/selfhost/gen-driver-files.sh`) in its own
  commit. T9's driver calls `Rt.Internal.runGroup`, so the compiler that builds the driver must know it: regenerate
  `bootstrap/` (bayan.c, bayan-rt.c, bayan-rt.h) in its own `chore(bootstrap): regenerate bayan.c` commit after T6;
  the main session regenerates it again at merge.
- Timing claims (2 s, the grace per depth) are measured on this VM and written into *Status* with the numbers.
- Run the tests each task touches: `runtime/tests`, the new `run/` case, `src/driver` blocks for `test.byn`,
  `golden.byn`, `mutate.byn`, `scripts/selfhost/result-cache` tests. The full suite runs on wp1 at merge, not here.
- Tick each task in 029-tasks.md as it lands. Push only this branch; do not merge, rebase onto other branches, or
  force-push.

## Status

Status line (edit in place, newest state only): T5, T6 and T9 done on Linux (this VM); macOS runs and the wp1 Windows run owed.

For each task: the commit(s), the tests run and their counts, measured times, and what is owed on macOS or Windows.

Branch: `claude/autocontext-250k-zjmk0d` (the session's assigned branch, cut from this handoff's commit 54590e0d3, in place of
`feat/029-interrupt-ccc`). VM: Linux 6.18, 4 CPUs, cc (gcc 13.3), zig 0.17.0 from the `ziglang` pip package (for L066 and the Windows
cross-compile only; `PATH` kept without it otherwise). Timing note: this VM's PID 1 (`process_api`) reaps orphans about 1.2 s late, so
an orphaned member keeps its group non-empty to `kill(-g, 0)` (a zombie) until then; the times below are upper bounds for a host whose
init reaps at once.

- **T5** — 0c92a857c (runtime: list, handler, depth, PDEATHSIG, `runGroup` path), d8e591092 (runtime.byn), 5f5785876 (result-cache
  `env` row and `interruptDepthDelivered`).
  - `bash runtime/tests/run.sh`: 20 ok, 0 failed, 15 skipped (Windows-only and no-Linux-export rows), with `interrupt.c` (14 checks)
    and `interrupt.c unreaped` (a fault build whose timeout SIGKILL fails). Measured: each forwarded signal to a sleeping timed child
    10–11 ms; a child ignoring the signal killed after the grace in 1516 ms (depth 0, limit 2 s); a second signal 300 ms into the grace
    ends the parent at 317 ms; ECHILD (SIGCHLD ignored) 11 ms. Break tests: ECHILD clause, PDEATHSIG, `runGroup`'s SIGTERM, the
    second-signal check, the inherited-ignore check and the child mask restore each removed fails its check.
  - `run/` cases with the new runtime: 454 passed, 3 pending (all of `run/`), the 35 `io-`/`env-` ones among them (Linux: fork path).
  - `tools/selfhost/result-cache.byn`: 137 passed, 2 failed of 139; the two are "unreadable" tests that cannot fail as root (uid 0
    here), unrelated. The depth table test and L066 pass (L066 needs zig on `PATH`).
  - Owed on macOS: `bash runtime/tests/run.sh` (interrupt.c builds there; the PDEATHSIG line is Linux only; macOS timed children take
    the spawn path with `POSIX_SPAWN_SETSIGMASK`) and the `run/io-run-*` cases (spawn path).
- **T6** — e7e405497 (runtime: `byn_rt_run_group` gives the code through an out parameter), ab0f5d4b2 (runtime.byn), d0f745b89
  (`interrupt-windows.c`), b570825f8 (builtin, lowering, golden `--package` for subdirectory run cases), 2716a0aa8
  (`run/rt-internal-run-group`, recorded with the built compiler), 03045be37 (`chore(bootstrap): regenerate bayan.c`; bootstrap-check
  OK).
  - `interrupt.c` "runGroup child gets SIGTERM": own group, listed, SIGTERM (not SIGINT) when the parent gets SIGINT.
  - `src/semantics` blocks 448 passed; `src/emitter` blocks 560 passed; `run/rt-internal-run-group` and `diag/rt-internal-*` pass;
    driver "run case" blocks 4 passed.
  - Owed on wp1: `runtime/tests/interrupt-windows.c` (cross-compiled here with zig for x86_64-windows-gnu; not run).
- **T9** — 68fe26c78 (drivers), 5138df79a and 142f8331c (`src/driver/test-interrupt.test.byn`, 7 blocks, all `@serial`).
  - The R6 runs, each started through `env -u BAYAN_INTERRUPT_DEPTH` with SIGINT at its default, SIGINT to the driver alone, every
    descendant and recorded pid gone (ms from SIGINT, harness runs): pool `--jobs 4` with a timed child ignoring SIGTERM 1762;
    `@serial` worker with a timed child ignoring SIGTERM 1635; `--jobs 1` 1230–1629; golden `--jobs 4` 1769; `bayan mutate --jobs 2`
    1663; nested (outer pool → outer test child → inner `bayan test` → inner test child → a timed child ignoring SIGTERM and SIGINT)
    1714, everything below the driver gone by about 830 ms. Driver exit 130 each time, and the caller (the harness, in the
    driver's process group) runs on. All 7 blocks pass; against the pre-029 driver the five SIGINT blocks fail with every process
    left.
  - `stty tostop` under `script`: the progress line draws and the run ends (3.05 s for three 3 s blocks). Watcher killed mid-run:
    exit 3, `test: the progress watcher stopped early` on each block, no live process.
  - Driver blocks: `pool:`, `serial:`, `mutate`, `tempDir`, `golden` filters 75 passed, 1 failed: L023 (`bayan-check --many` over every
    golden) times out at 60 s, as it does on the baseline compiler on this 4-CPU VM.
  - Owed on macOS: `bayan test --package src src/driver --only 'interrupt:'` (BSD `script` form is in the test).
  - `bootstrap/` was regenerated after T6 only, as the handoff says; T9's driver change is not in it yet (the main session regenerates at
    merge).

## Questions

Spec gaps and choices you had to make go here, each with the option you took (the most conservative one) and the
alternatives. Number them I029-1, I029-2, ….

- **I029-1 (T5) Depth "read once at startup".** The runtime has no hook every program runs at startup (`byn_args` runs only when
  a program reads its arguments), so `byn_rt_interrupt_depth` reads `BAYAN_INTERRUPT_DEPTH` once at its first call: the first
  spawn, which is also where the handler gets installed (it reads the value before installing). The runtime never sets the
  variable, so the value is the one the process started with. Alternatives: read in `byn_args` (not every program calls it); a
  constructor attribute (not C11).
- **I029-2 (T5) The list's size and a full list.** 8 entries (0.x runs one child at a time, plus a `runGroup` child). A full
  list refuses the start with `EAGAIN`, which `Io.run` reports as `other`. Alternative: a larger array.
- **I029-3 (T5) PR_SET_PDEATHSIG on `runGroup` children.** Only timed children get it, as the plan's *Linux parent death*
  names them. A driver killed with SIGKILL on Linux therefore leaves its `runGroup` `sh` and the workers running until they finish
  their blocks (outside R6, as a macOS parent killed with SIGKILL is). Alternative: give `runGroup` children PDEATHSIG too.
- **I029-4 (T5) `scripts/test.sh` normalization (decision 017 *Consequences*).** Not done: T5's files are the runtime, the 020
  tool and its lists file. The tool hashes min(its own depth + 1, 6), the string a child of the tool receives; the parts
  `scripts/test.sh` starts receive the inherited value as it is (the `env` row keeps it through `scrubbed`). Consequence: two
  inherited values that clamp alike (unset and `abc`) share a key while the parts see different strings. Owed: `test.sh`
  exports the normalized decimal (0 when unset) before the key, and the tool, started by `bayan run` (one more Bayān level),
  then hashes from that value; that needs a way to pass the delivered value to the tool (an argument), which 017 does not name.
- **I029-5 (T6) `Rt.Internal.runGroup`'s signature.** `runGroup(program: string, args: Span<string>) -> i32?`: the exit code,
  null when the child did not start, the wait failed, a signal ended it, or its output was not UTF-8 (`Io.run`'s
  `invalidUtf8` drops the code). Streams are captured and dropped, as the three callers ignored them. The test driver's message
  for null is `test: cannot start the worker pool, or it did not end normally` (it was `…: <IoError>`). Alternatives: mirror
  `Io.run` (`ProcessResult`, throws `IoError`), which needs `Io.run`'s special cases in calls, regions and ownership; inherit
  the streams.
- **I029-6 (T6) A `run/` case that calls `Rt.Internal.*`.** Golden run cases were never built as package `bayan`, so none could
  call the builtin (BYN2833). `goldenBuildArgs` now passes `--package <dir>` for a subdirectory case (`<name>/main.byn`) with a
  `package.byn` beside it, as `goldenDiag` reads a diag case's `package.byn`; `run/rt-internal-run-group/package.byn` copies
  `src/package.byn`. Alternatives: test `runGroup` only through `src/driver` test blocks; a `cli` case.
- **I029-7 (T6) Windows.** 017 item 5 has every child see the depth on Windows too, which T6's wp1 test checks, so `Io.run` on
  Windows now always builds an environment block (it passed NULL, inheriting, when `env:` was absent) with the variable set.
  `Io.runBatch` still passes NULL (the handoff's "no other Windows runtime change"): a batch file inherits the caller's value,
  not min(depth + 1, 6). Alternative: set it there too.
- **I029-8 (T9) The watcher's start and the early-exit check.** The plan's script always runs the watcher; T8 runs it only for a terminal
  (`BAYAN_TERMINAL`), and the driver has no isatty, so a `BAYAN_TERMINAL` run with no controlling terminal could not open `/dev/tty`,
  started no watcher, and with the T9 line `[ -e finished ] || kill -TERM 0` would have failed every block. The script now starts the
  watcher only when `true 2>/dev/tty` succeeds (a regular utility, so a failed redirection does not end `sh`), and `testPoolRun`
  reports `test: the progress watcher stopped early` only when `sh` did not end normally (`runGroup` null) and `finished` is missing.
  Alternatives: the plan's always-on watcher (draws nothing off a terminal), or no probe (a run without a terminal fails).
