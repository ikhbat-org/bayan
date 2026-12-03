# 017 — Interrupt grace shrinks with depth; depth handed down in `BAYAN_INTERRUPT_DEPTH`

Status: done; record, 2026-12-03.
Release: unscheduled
Sources: spec 029 plan N2 (`docs/specs/029-parallel-tests-assert-diff/029-plan.md` *Decisions*); decision 2026-12-03-016; owner, 2026-12-03.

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
1. **Grace by depth.** A process's grace is `max(200 ms, 1800 ms − 100 ms × depth)`. Depth 0 (a program started by
   anything that is not a Bayān program) waits 1.8 s; each Bayān level below waits 100 ms less, so a deeper level's
   SIGKILL always lands before its parent's.
2. **Depth is handed down, not guessed.** The runtime reads `BAYAN_INTERRUPT_DEPTH` once, at its first spawn of any
   kind. Every child the runtime starts gets `BAYAN_INTERRUPT_DEPTH` set to the parent's depth + 1,
   replacing any value inherited. The process tree is not walked.
3. **Clamped.** A missing, empty, non-decimal or negative value is depth 0; a value above 16 is 16. A bad value
   never refuses a spawn or prints anything.
4. **Only Bayān levels count.** A non-Bayān program between two Bayān levels passes the variable through unchanged
   (it inherits the environment), so the Bayān program below it still has a greater depth than the one above.
   A non-Bayān program that clears its environment resets the count to 0 below it; outside R6, as with leaving the
   group.
5. **POSIX only.** Windows ends a timed child's tree with its Job Object (decision 016 item 6) and has no grace; the
   variable is still set for children there, so a POSIX run below a Windows-started tool is unaffected.
6. **PDEATHSIG stays SIGKILL** on every timed spawn on Linux (decision 016 item 4), and the 029 tests check the
   signal number, so an ignored SIGTERM can never be what the child gets.

## Why
- The ordering the fix needs (a parent's grace outlasts its child's grace plus the child's SIGKILL and reaping) holds
  by construction: each level is 100 ms shorter than the one above.
- A handed-down number is exact; a process-tree walk counts unrelated ancestors (shells, terminals, `sudo`) and
  needs per-OS code (`/proc`, `sysctl`).
- Small: one `getenv`, one parse, one environment entry per spawn.

## Limits
- **Past 16 Bayān levels** every grace is the 200 ms floor and the ordering no longer holds. No test nests that deep.
- **Margin under load.** 100 ms per level is the slack for a child to SIGKILL and reap; a heavily loaded host can use
  more, and the parent then kills first. The R6 acceptance runs on the CI hosts measure it.
- **R6's 2 s bound is tight at depth 0.** The top level's SIGKILL lands at 1.8 s, leaving 200 ms to reap within R6's
  2 s; the R6 acceptance run measures it, and a miss there is a stop for a decision, not a quiet change of numbers.
- **Environment cleared** by a non-Bayān level: the count restarts at 0 below it (item 4).

## Rejected
- (a) One fixed grace: leaves a SIGTERM-ignoring server inside a test running after Ctrl-C, a common case.
- (b) as first written, depth from the process tree: counts ancestors that are not Bayān levels and needs per-OS code.
- (c) Return to the record (decision 015 item 4): the design 016 replaced.

## Consequences
- 029 R6's grace is this rule; plan N2 is resolved; T5 builds the depth read, the clamp and the per-spawn
  variable, with C tests for depth 0, a nested level, a bad value and a value above 16; T9's acceptance includes a
  SIGTERM-ignoring process two Bayān levels down on macOS and Linux.
- Decision 016 item 5 ("no environment variable carries group ids") still holds: the variable carries a depth, not
  a group id.
- Spec 020 R4: `BAYAN_INTERRUPT_DEPTH` joins the allow-list (an `env` row in `scripts/selfhost/result-cache.tsv`,
  added by 029 T5) and is hashed into the key like any allow-listed
  variable, because a unit whose environment lacked it would reset to depth 0. Its value is fixed for a given
  invocation chain, so keys stay stable; R18 gains its mutation test.
- Every program that starts a child now passes one extra environment variable to it; programs that print their
  whole environment show it. The progress log names this.
