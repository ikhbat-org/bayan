# Handoff to a cloud session (ccc): spec 027 IDE scenarios P1–P4 and the P1 benchmark (T134–T138)
Status: done (main session to review)
Release: unscheduled (planned for 0.5.0)
Sources: docs/specs/027-concurrency/027-tasks.md (section "IDE rows (plan T18)"), 027-spec.md (P1–P4, R6b, R10–R12),
027-plan.md (T18; Decisions 1 and 4)

Written 2026-12-08 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/027-ide-ccc`, cut from `feat/027-effects` at the commit that adds this file. Stdin, child streaming, child drop,
the chunk reads and Q1326 (a) are all merged there. One other branch runs at the same time, `feat/027-bounds-ccc`
(bounds, memory gate, `isBorrow`); the scope below keeps you apart from it. Read `AGENTS.md` first, then this file,
then `027-spec.md` (P1–P4 and the requirements they cite), `027-plan.md` (T18, Decisions 1 and 4), and the *Status*
of `docs/handoffs/2026-12-07-ccc-027-w3b.md` (how stdin, `Io.start`, child readers and `Child` drop were built; its
`run/child-*` and `run/stdin-*` cases are your models).

The main session cannot see your screen. It only reads what you push to this branch. Push early and often.

## Outcome wanted

The four IDE scenarios as tests and the P1 benchmark, each task ticked in `027-tasks.md` with its proof:

1. **T134** `tests/cases/run/ide-p1-ping.{byn,stdin,stdout}`: a server loop reads requests from stdin while another
   fiber runs a 2 s child; a ping request gets its reply written while the child still runs (show it in the output
   order, not by timing alone).
2. **T135** `tests/cases/run/ide-p2-streams.{byn,stdout}` + `tests/cases/inputs/ide-p2-child.byn` (the Bayān stand-in
   child): three fibers (stdin writer, stdout reader, stderr reader) on one child; 10,000 lines on each stream, the
   first line read before the child exits, no deadlock, exit code returned.
3. **T136** `tests/cases/run/ide-p3-cancel.{byn,stdout}`: cancel the fiber that owns a child with grandchildren;
   `defer canceling` runs, the process tree is gone within 100 ms, other fibers keep running. Record whether the 1 s
   kill-wait (Decision 4) holds or should change, with the numbers you measured.
4. **T137** `tests/cases/cli/Spec027IdeTests/p4-bayan-run/` (`args`, `expected.stdout`, `expected.exitcode`, as the
   other `cli/` case directories have): T134's program through `bayan run` with one worker prints the same.
5. **T138** `bench/programs/ide-ping/main.byn` + a `bench/README.md` row: median ping reply time. Measure on Linux
   here (unloaded run, say how many samples); macOS and Windows numbers are taken by the main session. Record
   whether the 1 MiB stack (Decision 1) holds.

## Protocol

1. **First push within 15 minutes:** a `docs: ccc started` commit touching *Status* below;
   `git push origin feat/027-ide-ccc`.
2. **After each task:** commit, update *Status* (done/blocked, what ran and its counts, the break test), push.
3. **Blocked or a spec gap:** write it under *Questions* (the most conservative option you took meanwhile), push, go on.
   Nobody is watching live. Do not invent behaviour the spec does not state. A runtime or compiler bug that a
   scenario exposes is a finding: write it under *Questions* with the smallest program that shows it; do not fix
   compiler or runtime code on this branch.
4. **Finished:** last line of *Status* is `DONE <short sha>`; push. The main session runs macOS and Windows, reviews
   and lands the branch. No PR, no merge, no other branch.
5. Follow-up messages from the main session may arrive in this conversation; treat them as instructions from the same
   owner-run session that wrote this file.

## Rules

- Commits: Conventional prefixes, no AI attribution lines, no `Co-Authored-By`.
- **Case sources and expected files in separate commits.** Expected files come from `BAYAN_UPDATE=1`, never typed.
  Install `scripts/ci/pre-commit.sh` as `.git/hooks/pre-commit` (a two-line wrapper that `cd`s to the top of the work
  tree and runs it); check with `bash scripts/ci/freeze-check.sh` before each push.
- New `run/` cases add lines to `tests/cases/emit/run-c.sha256` (regenerate it as the w3b *Status* describes); no
  existing line may change.
- Each case must be deterministic: no output that depends on scheduling order unless the scenario forces the order
  (as `run/stdin-two-readers` prints totals only). Timing claims (100 ms, "while the child runs") are shown by
  ordering or by an `Uptime` bound with wide margin, never by a tight sleep race.
- Use `Fiber.yieldNow()`, `Uptime`, `Io.start`, `ChildReader.readLine(max:)`, `Io.stdin.readLine(max:)` as they exist;
  no new std or runtime API.
- No `in` parameter modifier in new code (spec §10). Example names follow the repo's examples (Aisha, Bilal).
- **Scope (yours):** the files named in T134–T138 above, `tests/cases/emit/run-c.sha256` (new lines only), the
  T134–T138 ticks in `027-tasks.md`, one entry in `docs/bayan-progress-log.md`. If the `cli/` harness needs the new
  `Spec027IdeTests` class registered somewhere under `src/driver/`, that one registration line is yours too; say so
  in *Status*.
- **Not yours:** `runtime/`, `src/` (except that registration line), `lib/`, `src/driver/bounds.byn`,
  `scripts/release/`, `docs/memory-leaks.md` (all `feat/027-bounds-ccc`'s or nobody's).
- Never force-push, delete a branch, or push to `dev`/`main`. Main thread only: no subagents.

## How to build and test

1. `bash scripts/bootstrap-build.sh --out tmp/ccc` builds `tmp/ccc/bayan-stage1`; `export BAYAN_EXE=$PWD/tmp/ccc/bayan-stage1`.
2. Run only what you touch: `tmp/ccc/bayan-stage1 test tests/cases --only 'run/ide-'`, `--only 'cli/Spec027IdeTests/'`,
   `--only 'emit/'`. Before `DONE`, also `--only 'run/child'` and `--only 'run/stdin'` (must not move).
3. Run each new case 5 times in a row; all 5 pass, or the case is not deterministic yet.
4. Break test for each case: make the scenario fail on purpose (e.g. for T134 the server loop awaits the child before
   replying; for T136 drop the cancel; for T135 read stdout and stderr in one fiber) and show the case fails, then
   restore with `git checkout --`. Record each break in *Status*.
5. You run Linux only. List every macOS/Windows check as "not run here".

## Status

- 2026-12-08 brief written; waiting for the session to start.
- 2026-12-08 ccc started on Linux; building stage1.
- Setup: `scripts/bootstrap-build.sh --out tmp/ccc` (2 m 35 s), pre-commit hook installed. `freeze-check.sh` failed
  already at the base 66c091f1c (42 lines: the w3b expected files had no FREEZE.tsv rows, `run-c.sha256` and
  `io-stdin-read.stdout` digests stale). The installed hook staged all those rows with T134's expected commit, so
  FREEZE.tsv now carries the w3b rows too; `freeze-check.sh` is `ok` from then on.
- T134 done (case 21aae1fe1, expected ae7693538): `run/ide-p1-ping`. `runner` starts `sh -c "echo started; sleep 2; echo finished"`,
  reads `started`, signals `server` over a channel, then parks on the next line; `server` reads `ping N` lines from
  stdin and prints `reply pong N` at once. All three replies and `quit` print before `runner: child finished`.
  `emit/run-c.sha256`: 1 new line, no other change. 5 of 5 runs pass (2.3 s each). Break: `runner` signals only after
  the child's last line (the server awaits the child before replying): fails at line 2 (`runner: child finished`
  where `server: child is running` was expected). Restored.
- T135 done (case 44c47d3ae, expected ef1816200): `run/ide-p2-streams` + `inputs/ide-p2-child.byn`. The case builds the
  stand-in with `$BAYAN_EXE build` into its work directory (as `run/script-run-moved-panic` uses `$BAYAN_EXE`) and
  starts the binary; not `bayan run`, which holds a program's output until it exits (Questions, IDE-1). `writer`
  writes `line 1`, waits on a channel until `outReader` has read `out line 1`, then writes lines 2..10000 and closes
  stdin, so the first line is read while the child runs (it exits only at the end of its stdin). `outReader` and
  `errReader` each count 10,000 lines in order; `wait()` returns 7. `// os: unix` (the run builds a file with no
  `.exe`); Windows not run here. `emit/run-c.sha256`: 1 new line. 5 of 5 runs pass (0.3 s each). Break: stderr read
  in the same fiber after stdout is done: the case times out at the harness's 60 s (the child blocks on a full
  stderr pipe); no stand-in process left behind afterwards. Restored.
- T136 done (case b76bb3040, expected 5d0aacbf7): `run/ide-p3-cancel`. `request` (with `defer canceling`) owns
  `sh -c "echo $$; exec sleep 30"`, sends the pid and parks on the child's stdout; `canceler` (holding
  `src.share()`) cancels; the unwind drops the `Child` and runs `defer canceling`; `main` continues after
  `scope(cancel: src)`, finds the pid gone (`kill -0`) and the cancel-to-scope-end time under 100 ms; `ticker` in the
  outer scope does all 20 ticks (10 ms apart), `Fiber.isCanceled()` false throughout, and prints last.
  `emit/run-c.sha256`: 1 new line. 5 of 5 runs pass (0.5 s each). Break: `src.cancel()` removed: fails at line 3
  (`(no cancel)` where `request: defer canceling ran` was expected), after 30 s (the child's own sleep). Restored.
  Measured (Linux, this container, a scratch copy printing the time): cancel to scope end, child reaped, n=20:
  min 113 µs, median 135 µs, max 259 µs. **Decision 4's 1 s kill-wait holds**: SIGKILL'd children are reaped in
  well under 1 ms, so the wait is only a ceiling for a process that cannot die at once (e.g. in an uninterruptible
  sleep); nothing measured argues for changing it. A grandchild (`sleep 30 &` started by the child) survives the
  cancel, as Q1311 (a) says (Questions, IDE-2); the case does not check grandchildren.
- T137 done (case d66b2f8e3, EXPORT row 276d813dc, expected ea0964ced): `cli/Spec027IdeTests/p4-bayan-run/` with `args`
  (`run <repo>/tmp/p4/ide-p1-ping.byn`), `input.byn` (byte-identical to `run/ide-p1-ping.byn`, `cmp` checked),
  `stdin` (same as `.stdin`), `expected.stdout` (identical to `run/ide-p1-ping.stdout`, `cmp` checked), empty
  `expected.stderr`, `expected.exitcode` 0. No registration under `src/driver/` was needed (the `cli/` walk finds the
  class); freeze-check refuses a `cli/` class with no `tests/cases/EXPORT.tsv` row, so I added one (`0` tests, `1`
  case, "added after csharp-final", as `SelfhostDriverModeTests`), in its own commit since the hook keeps expected
  files apart. 5 of 5 runs pass (2.3 s each). Break: T134's break in `input.byn`: fails at line 2. Restored. The text
  is the same; the timing is not (`bayan run` holds the output until exit, Questions IDE-1).
- T138 done on Linux (a9cf7d6a6): `bench/programs/ide-ping/main.byn` (`serve` mode is the P1 server: one fiber keeps
  `sleep 30` running, one answers `ping N` with `pong N`; client mode starts the server, 100 warmup pings, then
  `--runs` measured ones, write-to-reply-line each) and a `bench/README.md` section with an OS table. Built
  `--mode fast`, load average 0.28 on 4 CPUs, 5 runs × 1000 pings: per-run medians 27, 27, 29, 29, 29 µs (p90 31–36
  µs, max 79–274 µs); the P1 bound is 10 ms. macOS and Windows rows: not run here. **Decision 1's 1 MiB stack
  holds** for P1: the reply time does not depend on it (the stack is reserved, not touched), and the server (two
  fibers, one child) peaked at VmHWM 1.9 MB with VmSize 6.0 MB over 5000 pings (`/proc/<pid>/status` sampled every
  5 ms by a scratch wrapper). The size is a fixed `#define` in `runtime/bayan-rt.c:4911`, so no other size was
  measured (not this branch's code).
- Final runs (Linux): `run/child` 17, `run/stdin` 7, `emit/` 1, `run/ide-` 3, `cli/Spec027IdeTests/` 1, all pass;
  `freeze-check.sh` ok; `input-blobs.test.sh` ok. Not run here: macOS and Windows (all of T134–T138; T135 is
  `// os: unix`), `scripts/test.sh` full run.
- Files outside the named list: `tests/cases/EXPORT.tsv` (one row, T137) and `tests/cases/FREEZE.tsv` (written by
  the pre-commit hook). Nothing under `src/`, `runtime/` or `lib/` changed.
- DONE 65f198563

## Questions

- IDE-1 (P2, P4, R12) `bayan run` captures the program's stdout and stderr with `Io.run` and writes them after the
  program exits, stdout first (`t5Start`, `src/driver/build.byn:891`, spec Q5); stdin is inherited. So under
  `bayan run` an IDE server's ping reply reaches the client only when the server exits, and a Bayān child started
  with `bayan run` delivers no line before it exits. Smallest program: `tests/cases/inputs/ide-p2-child.byn` fed
  `(echo "line 1"; sleep 1; echo "line 2")`: the built binary prints `out line 1` at once, `bayan run` prints all
  four lines together after 1 s. P4 says the P1 program "behaves the same" under `bayan run`: the text is the same
  (T137 compares it), the timing is not. *Conservative option taken:* T135 builds the stand-in and starts the
  binary; T137 compares the output text only. *Open:* whether `bayan run` should hand the program its own
  stdout/stderr (exec or inherited handles) so P4 holds for timing too. Who decides: owner.

- IDE-2 (P3) The brief and the T136 task line say "a child with grandchildren … the process tree is gone within
  100 ms"; spec P3 now says "the child is gone within 100 ms (Q1311 (a): the child alone, not its process tree)".
  Measured: the grandchild survives the cancel (it is in the parent's process group and is not signalled).
  *Conservative option taken:* the case follows the spec, checks the child only and starts no grandchild. *Open:*
  reword the T136 task line ("the child is gone") to match P3. Who decides: owner (027-tasks.md text).
