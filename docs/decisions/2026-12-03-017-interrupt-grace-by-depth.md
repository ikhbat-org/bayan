# 017 — Interrupt grace shrinks with depth; depth handed down in `BAYAN_INTERRUPT_DEPTH`

Status: done; record, 2026-12-03.
Release: unscheduled
Sources: spec 029 plan N2 (`docs/specs/029-parallel-tests-assert-diff/029-plan.md` *Decisions*); decision 2026-12-03-016; owner and Neon, 2026-12-03.

Owner decision on 029 plan N2: option (b), with the depth handed down by the runtime instead of read from the
process tree.

## Problem
Under decision 016 every level that receives an interrupt forwards it, waits a grace period, then SIGKILLs the
groups it created. With one grace for every level, the top level's grace ends first and its SIGKILL takes the
level below before that level has stopped its own children. Example: on Ctrl-C, `bayan test` → test worker → a
Bayān program in a test → `my-server`, which ignores SIGTERM. The worker's group dies, the Bayān program with it,
and `my-server`, in a group of its own, runs on. On Linux `PR_SET_PDEATHSIG` (SIGKILL, decision 016 item 4) ends
`my-server` when it leads its group, but not processes it started; macOS has no such backstop.

## Decision
1. **Grace by depth.** For depths 0 to 5 a process's grace is `max(150 ms, 1500 ms − 250 ms × depth)`. Depth 0 (a
   program started by anything that is not a Bayān program) waits 1.5 s; each Bayān level below waits 250 ms less
   (1500, 1250, 1000, 750, 500, 250 ms), so a deeper level sends its SIGKILL before its parent does; that send is
   all the ordering needs, since what the child kills is already dead when the parent's SIGKILL takes the child.
   The 250 ms step is larger than the handler's 100 ms poll after its SIGKILL, so a child usually finishes
   reaping too before its parent gives up; 1.5 s plus that 100 ms poll leaves 400 ms of R6's 2 s. The poll ends as
   soon as the groups are empty (10 ms ticks, usually 10 to 20 ms); a group still alive at the cap is in
   uninterruptible I/O, which neither a longer cap nor the parent's SIGKILL can end. **Depth 6 has no grace**: it
   sends SIGKILL to its groups at once, then polls up to the 100 ms cap, so it is done 150 ms inside depth 5's
   250 ms.
2. **Depth is handed down, not guessed.** The runtime reads `BAYAN_INTERRUPT_DEPTH` once, at runtime startup. Every
   child the runtime starts gets `BAYAN_INTERRUPT_DEPTH` set to min(depth + 1, 6), replacing any value inherited or
   given in an explicit `env:` map. The process tree is not walked.
3. **One maximum, M = 6.** The value is read as ASCII digits only. Unset, empty, or anything that is not a plain run
   of ASCII decimal digits (a sign, a space) is depth 0; leading zeros are allowed (`00` is 0, `007` is 6 after the
   clamp); a value above 6, of any length, is 6 (no integer overflow: a run of digits is compared without being
   converted). A bad value never refuses a spawn or prints anything.
4. **Only Bayān levels count.** A non-Bayān program between two Bayān levels passes the variable through unchanged
   (it inherits the environment), so the Bayān program below it still has a greater depth than the one above.
   A non-Bayān program that clears its environment resets the count to 0 below it; outside R6, as with leaving the
   group.
5. **POSIX only.** Windows ends a timed child's tree with its Job Object (decision 016 item 6) and has no grace; the
   variable is still set for children there, so a POSIX run below a Windows-started tool is unaffected. This
   replaces decision 016 item 6's "adds no group-id variable (decision 2026-12-03-017 adds `BAYAN_INTERRUPT_DEPTH`)"; a wp1 runtime test (T6) checks the child sees
   it.
6. **PDEATHSIG stays SIGKILL** on every timed spawn on Linux (decision 016 item 4), and the 029 tests check the
   signal number, so an ignored SIGTERM can never be what the child gets.

## Why
- The ordering the fix needs (a parent's grace outlasts its child's grace plus the child's SIGKILL and reaping) holds
  by construction: each level is 250 ms shorter than the one above.
- One fixed grace fails already at depth 1, not only deeper: in `bayan test`, golden and `--mutate` runs the driver
  (its `runGroup` `sh`) and the worker (its timed test child) are two forwarding levels, so with equal graces the
  driver kills the worker before the worker kills a test child that ignores SIGTERM (Neon, 2026-12-03).
- Depth counts the levels: driver 0; the worker `sh` and the worker it starts 1 (`sh` passes the variable on);
  the test child 2; a Bayān program it starts 3. A `bayan test` started by a test child is a driver at 3, its
  worker `sh` and worker at 4, its test child at 5; a Bayān tool inside that test child is at 6.
- A handed-down number is exact; a process-tree walk counts unrelated ancestors (shells, terminals, `sudo`) and
  needs per-OS code (`/proc`, `sysctl`).
- Small: one `getenv`, one parse, one environment entry per spawn.

## Limits
- **Depth 6** (a Bayān tool starting a nested `bayan test` inside a test) skips the grace, so it keeps 150 ms of
  headroom inside depth 5's 250 ms; levels past 6 share depth 6's behavior. T9 measures it on the CI hosts; a miss
  is a stop for a decision.
- **Margin under load.** 250 ms per level is the slack for a child to SIGKILL and reap; a heavily loaded host can use
  more, and the parent then kills first. The R6 acceptance runs on the CI hosts measure it; a miss is a stop for a
  decision, not a quiet change of numbers.
- **Environment cleared** by a non-Bayān level: the count restarts at 0 below it (item 4).
- **Second signal.** A second signal reaches only the level it is sent to (the levels below lead their own
  groups); that level SIGKILLs its groups at once (decision 016), skipping the ordering. On macOS the levels below
  already got the first forwarded signal and keep running their own handlers, so their graces still end the
  processes under them. On Linux the killed level's timed children get PDEATHSIG SIGKILL mid-grace; that ends each
  group leader only, so non-leader members of the groups those children made (`sleep` in
  `sh -c 'trap "" TERM; sleep 100'`) can outlive it. R6's acceptance uses one signal.
- **Acceptance at depth 0.** The worst case (1.5 s grace + 100 ms poll = 1.6 s of R6's 2 s) is measured only when
  the driver under test runs at depth 0. A Bayān harness cannot remove the variable (item 2 overrides `env:`), so
  T9's harness starts the driver through `env -u BAYAN_INTERRUPT_DEPTH` (a non-Bayān level, item 4).

## Rejected
- (a) One fixed grace: leaves a SIGTERM-ignoring server inside a test running after Ctrl-C, a common case.
- (b) as first written, depth from the process tree: counts ancestors that are not Bayān levels and needs per-OS code.
- (c) Return to the record (decision 015 item 4): the design 016 replaced.
- Two fixed tiers (`runGroup` 1.2 s, timed child 0.5 s; Neon's fallback): covers a plain `bayan test` but not a
  nested one or a Bayān program inside a test.
- A grace budget in the variable instead of a depth (`BAYAN_GRACE_MS`, each level passes its grace minus a step;
  Neon's pick): the same ordering; the owner chose to hand down the depth, which keeps the numbers in the runtime.

## Consequences
- 029 R6's grace is this rule; plan N2 is resolved; T5 builds the depth read, the clamp and the per-spawn
  variable, with C tests for depth 0, a nested level, a bad value and a value above 6; T9's acceptance includes a
  SIGTERM-ignoring process two Bayān levels down on macOS and Linux.
- Decision 016 item 5 ("no environment variable carries group ids") still holds: the variable carries a depth, not
  a group id.
- Spec 020 R4: `BAYAN_INTERRUPT_DEPTH` joins the allow-list (an `env` row in `scripts/selfhost/result-cache.tsv`,
  added by 029 T5) and is hashed into the key like any allow-listed variable; it is not added to the
  delivered-not-hashed exception, which stays `BAYAN_TEST_RUN_ID` only. Reason (Neon): tests that send Ctrl-C to
  their own children can depend on the depth. The key holds the string the unit's process receives, as R4 and R18
  require of every allow-listed value: from a Bayān tool, the decimal of min(its own depth + 1, 6) (item 2
  overrides an explicit `env:`, so the tool cannot hash the value it passes; a tool at depth 5 delivers and
  hashes `6`); from `scripts/test.sh` (bash, not a Bayān level), the value normalized before delivery by string
  rules, not bash `$((...))` (which misreads octal `08`/`09`, `010`, and overflows): the same mapping as item 3,
  exported as the normalized decimal, and `0` when unset, so the delivered environment equals the hashed value.
  A table test (T5) checks the tool's computed string against what a child of the runtime receives. Entry paths
  that start `bayan test` at different depths (`scripts/test.sh` from a shell at 0, a Bayān tool at 1 or more)
  keep separate entries: fewer hits, never a wrong one. R18 gains its mutation test.
- Spec 020 gains a rule: an interrupted run is never recorded (020 R9, citing this decision).
- Every program that starts a child now passes one extra environment variable to it; programs that print their
  whole environment show it. The progress log names this.

## Review record
Neon full-context check 2026-12-03: 1 HIGH (clamp vs delivery range), 2 MEDIUM (depth-6 step, test.sh
normalization), 1 LOW, all applied. Open for T9: whether the 100 ms poll can be shortened is not changed here.
