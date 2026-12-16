# 029 — Parallel test blocks and a diff on a failed `==`
Status: draft
Release: unscheduled (after spec 020 and the build-cache key task; before spec 027)
Sources: owner decisions 2026-12-02 (asks 2 and 3, with Neon's and an independent Opus review's conditions); `work/tasklist.md` T6; `docs/bayan-spec.md` §20
Created: 2026-12-02

## Problem
`bayan test` builds one test binary and then runs each `test` block as its own child process, one after another. A
run of 113 blocks took 188 s, using one core at a time. `bayan test --jobs` is refused for test
blocks today, while golden-case runs already accept it.

When `assert a == b` fails on two long strings, lists, maps or structs, the power-assert tree prints both values in
full, one above the other. Finding the one changed line or field by eye is slow and error-prone:

```
✗ receipt text                                  receipt.byn:12
  assert render(order) == expected
         │             │  │
         │             │  "Aisha\n2 × dates  4.00\n1 × laban 1.50\nTotal 5.50\n"
         │             false
         "Aisha\n2 × dates  4.00\n1 × laban 1.25\nTotal 5.25\n"
```

Bayān 0.x has no threads or tasks in the runtime (spec 027 brings them). Any parallelism before 027 must come from
separate processes, and must not add public API that 027's `spawn` makes redundant.

## Goals
- A test run uses the machine's cores: the std package's test blocks on wp1 finish in at most half the serial time.
- A parallel run prints the same report as a serial run of the same blocks with the same outcomes.
- A failed `==` on structured or long values shows which lines, elements or fields differ, in at most 40 lines.

## Non-goals
- Parallel test blocks on Windows before spec 027 (it has no `sh`; runs stay serial there).
- A new std API for starting children without waiting.
- Expected/actual semantics for `==`; a fluent assertion API (spec §20: none).
- A `--diff-lines` flag or any configurable diff size.
- Diffs for `!=`, `<`, `fails` or other assertion forms.

## User stories
- As a Bayān developer, I want `bayan test` to use all my cores, so the edit-test loop stays short.
- As a CI maintainer, I want a parallel run's report to match a serial one, so goldens and logs stay stable.
- As a test author, I want a failed `==` on two receipts to point at the changed line, so I see the bug at once.
- As a test author whose blocks write files, I want my own scratch directory, so parallel blocks never collide.

## Requirements

### Parallel test blocks
- R1 `bayan test --jobs N` runs up to N test blocks at once on hosts with `sh`. Each worker process takes the next
  unrun block from a shared counter when it finishes one; blocks are not pre-split into fixed slices.
- R2 Without `--jobs`, N for test blocks is the number of online CPUs, capped at 8. The CPU count is a
  runtime-internal function the test driver reaches through a driver-only builtin (`Rt.Internal.*`, allowed only in the
  package named `bayan`, `src/package.byn`; decision 2026-12-03, plan N1); it adds no std API. `--jobs 1` runs serially. The golden
  case runner keeps its own default of 4; one flag having two defaults by path is stated in `bayan test --help`.
- R3 On Windows, runs are serial. A warning is printed only when `--jobs` greater than 1 was given explicitly; the
  default prints nothing.
- R4 The report lists results in source order: a block's result is printed only after every earlier block's result.
  The report is identical to a serial run with the same outcomes (timings aside).
- R5 The existing tty-only progress line on stderr changes from naming the one running block to naming every
  running block (shortened to the terminal width). With stderr not a terminal nothing is written, as today.
- R6 Interrupting the run (SIGINT) stops every worker and every test child it started; no test process outlives
  `bayan test`. Test children run in their own process groups today (`runtime/bayan-rt.c` `setpgid` for a timed
  child), so a terminal interrupt does not reach them. Whoever creates a group stops it (decision
  2026-12-03-016): every Bayān program that receives SIGINT, SIGTERM, SIGHUP or SIGQUIT while it has groups it
  created and has not reaped sends the same signal to each (SIGTERM to the group of a worker `sh`, whose background
  jobs ignore SIGINT and SIGQUIT), waits for them (SIGKILL on a group still running after a grace period that is 250 ms shorter at each deeper Bayān level (depth 6 has none), decision 2026-12-03-017),
  then exits by that signal. Each level forwards to the next, so a test child, a Bayān child it starts, and a
  `bayan test` nested in a test child (Q3) are all reached, in `bayan test`, `--mutate` and golden runs alike.
  On Linux a timed child's leader also dies with its parent (`PR_SET_PDEATHSIG`; not its other group members). An
  inherited ignore stays: a process started with a signal ignored does not forward it. No pipe, file descriptor or
  environment variable carries group ids. Windows keeps its Job Object per timed child. A non-Bayān child that leaves
  its group (`setsid`, `sh -m`), and on macOS a parent killed with SIGKILL, are outside R6 (Q2).
  This changes every Bayān program with a timed child running: before, the child kept running after the parent's
  interrupt. It is runtime-internal work, not a public signal or child API, so it adds nothing spec 027 makes
  redundant.
- R7 `Test.tempDir()` returns a directory unique to the running block, `tmp/test-<runid>-<n>/`. The run id reaches
  each test child in `BAYAN_TEST_RUN_ID`, the one variable spec 020 R4 delivers without hashing: `bayan test` sets
  it and overwrites any value the caller set, `Env.get` returns absent for it, and only `Test.tempDir()` reads it
  (decision 2026-12-03-015). A golden that would print a `Test.tempDir()` path normalizes it to `{tmp}`. The block's own
  process creates it, empty, on the first call, so once spec 020's verifier applies its decision 9, reads under it
  are own writes of the same test part. The runner removes it when the block passes and keeps it when the block
  fails or times out; each run holds an OS file lock on `tmp/test-<runid>.lock` for its whole life, and the next
  `bayan test` run in the same package removes, before it starts, every kept directory whose run's lock is not
  held (a concurrent run's directories stay); an entry named like a block directory with no lock file of its run beside it
  was not made by a run (a run's lock file outlasts its directories) and stays. Kept directories therefore last until the next run starts. Two blocks in the same or in concurrent runs never get the same
  directory. `Io.Simulated` (§20) is not built yet: test blocks write the real file system, which is the case R7
  and R8 exist for. When `Io.Simulated` lands, its spec decides where the directory lives.
- R8 A block marked `@serial because "…"` never runs at the same time as any other block. Serial blocks run alone,
  after the parallel blocks, in source order. `@serial` takes its `because` reason the way other attributes do.
- R9 The std library's own test blocks that write files use `Test.tempDir()`; `@serial` only where a block must
  touch a fixed shared path. The std suite passes under the default `--jobs`.
- R10 Per-block timeouts, the pass, fail, pending and timed-out statuses, the `--changed` skipped count, `--only`,
  `--json` output and exit codes behave as in a serial run. `--coverage` merges each block's counters into one
  report equal to a serial run's. `--mutate` stays serial; an explicit `--jobs` greater than 1 with `--mutate`
  prints the same kind of warning as R3 and runs serially.

### Diff on a failed `==`
- R11 When `assert a == b` fails, both sides have the same type, the type is a string, list, map or struct, and
  either side is multi-line or wider than 80 columns when printed, a diff is printed under the power-assert tree. The
  80-column threshold is fixed, never the terminal width.
- R12 The diff header labels the sides by their source text: `- left: <source>` and `+ right: <source>`. A source
  text longer than 60 columns, or spanning more than one line, is shortened to bare `left` / `right`.
- R13 Strings diff by line. Lists diff one element per line, maps one entry per line sorted by each key's printed
  form (so every key type has an order; keys whose printed forms are equal keep the left map's iteration order,
  then the right map's), structs one field per line. A single changed field or element shows as one
  `-`/`+` pair.
- R14 Invisible differences are shown: `\r`, tabs and trailing spaces are printed escaped in diff lines.
- R15 Within a changed single-line string, a caret marks the first differing column, counted in display columns of
  the printed (R14-escaped) line, so the caret sits under the character shown. On a line containing right-to-left
  text, the caret is replaced by `first difference at column N`, N counted the same way.
- R16 At most 40 diff lines are printed, then `… N more lines`, where N counts the diff lines not printed from the
  input that was diffed (after any R17 cut). The header line and the R17 note are not diff lines.
- R17 Each side over 128 KiB is diffed on its first and last 64 KiB, and a one-line note says the middle was
  omitted. When the two sides agree on both ends, the note says the difference lies in the omitted middle. The
  diff's time and memory are bounded for any input size: no quadratic blow-up.
- R18 Values that do not meet R11 keep today's power-assert output unchanged.

## Acceptance criteria
- R1/R2: Given the std package on wp1 (Debian WSL), when `bayan test std` runs with no flags, then its wall time,
  median of 3 runs, is at most half the median of 3 `--jobs 1` runs. This is a release-gate measurement on that
  host, not a CI test.
- R2: `bayan test --help` names `--jobs` with both defaults: the CPU count capped at 8 for test blocks, 4 for
  golden case directories.
- R4: Given a package with failing, passing, pending and timed-out blocks, when it runs with `--jobs 1` and with
  `--jobs 8`, then the two reports are identical once durations are masked.
- R6: Given a run with blocks that sleep and blocks that start a timed child which sleeps, when SIGINT arrives,
  then within 2 s no process started by the run, at any depth, is running.
- R7/R8: Given two blocks writing `a.txt` under `Test.tempDir()` and two `@serial` blocks writing a shared file,
  when run with `--jobs 8` a hundred times, then no run fails.
- R11–R13: Given the receipt example above, the output under the tree is:
  ```
    diff (- left: render(order), + right: expected):
      Aisha
      2 × dates  4.00
    - 1 × laban 1.25
    + 1 × laban 1.50
    - Total 5.25
    + Total 5.50
  ```
- R16/R17: Given two 1 MiB strings that differ on every line, then the output under the tree is the header, the
  omitted-middle note, at most 40 diff lines and one `… N more lines` line, and the test child's peak RSS stays
  under 64 MiB above the same child asserting two equal 1 MiB strings. On wp1 the failing assertion's output is
  complete within 2 s of the assertion running.

## Law candidates
- For every set of block outcomes, the report of a `--jobs N` run equals the report of a `--jobs 1` run, durations
  masked (R4).
- For every pair of values of any size, the diff prints at most 40 diff lines plus at most one header line, one
  omitted-middle note and one `… N more lines` line (R16, R17).
- For every run, no two concurrently running blocks share a `Test.tempDir()` directory (R7).

## Spec changes
`docs/bayan-spec.md` is amended in the changes that build each part:
- §20: `Test.tempDir()`, a per-block scratch directory created by the block on first call (R7).
- §20: `@serial because "…"`, a test block attribute; the block runs alone after the parallel blocks (R8).
- §20: parallel test blocks and the source-order report (R1, R4).
- §20: the diff printed under the power-assert tree on a failed `==` (R11–R17), beside the existing assert
  failure output.
- §21.2: the `bayan test` row gains `--jobs N` for test blocks and its default (R2, R3).
`work/tasklist.md` T6 is updated to name every item in this list.

## Open questions
The owner settled asks 2 and 3 on 2026-12-02; `/plan` picks how workers share the counter and how a block's result
reaches the parent. The four questions from the 2026-12-02 review:
- Q1 (R6, R7 vs spec 020 R4) — **resolved, owner 2026-12-03** (decision 2026-12-03-015): the run id travels in
  `BAYAN_TEST_RUN_ID`, spec 020's single delivered-not-hashed variable, runner-owned and hidden from `Env.get`;
  020's nightly run compares two runs with different run ids and working directories. Its process-group record
  (item 4) is superseded by decision 2026-12-03-016: each spawner forwards interrupts to the groups it created.
- Q2 (R6 scope) — **resolved, owner 2026-12-03** (decision 2026-12-03-016): R6 covers every process that stays in
  a group a Bayān program created; a non-Bayān child that leaves its group, and on macOS a parent killed with
  SIGKILL, are out of scope (no subreaper).
- Q3 (LOW) — **resolved, owner 2026-12-03** (decision 2026-12-03-016): a nested run is reached because each level
  forwards to the next; no record is shared.
- Q4 (LOW) — answered conservatively by the dispatcher: the next run removes a kept directory and its
  `tmp/test-<runid>.lock` together, only when it can take that lock; where the lock cannot be taken or does not
  hold (Windows, WSL drvfs), it removes nothing of another run's. The lock is a runtime-internal primitive this spec
  adds, not a public API.
