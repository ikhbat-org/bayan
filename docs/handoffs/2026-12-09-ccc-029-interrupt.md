# Handoff to a cloud session (ccc): spec 029, interrupt forwarding (T5, T6, T9)
Status: open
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

Status line (edit in place, newest state only): not started.

For each task: the commit(s), the tests run and their counts, measured times, and what is owed on macOS or Windows.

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
  names them. A driver killed with SIGKILL on Linux therefore leaves its `runGroup` `sh` and the workers running (each worker's
  timed test child dies with its worker only if the worker dies). Alternative: give `runGroup` children PDEATHSIG too.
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
