# 016 — Interrupts: the spawner forwards to the groups it created

Status: done; record, 2026-12-03.
Release: unscheduled
Sources: spec 029 R6, Q2, Q3 (`docs/specs/029-parallel-tests-assert-diff/029-spec.md`); decision 015 item 4; owner pick (a) with the forwarding redesign, 2026-12-03.

Supersedes item 4 of decision 015 (the process-group record over an inherited pipe). Items 1–3, 5 and 6 of 015
stand.

## Problem
A timed child runs in its own process group (`runtime/bayan-rt.c` `byn_fork_exec` `setpgid`, and
`POSIX_SPAWN_SETPGROUP` on the spawn path), so a terminal interrupt does not reach it. Decision 015 item 4 had every
Bayān process report each group it creates to a record the driver reads, and the driver end every recorded group.
Three review loops on the 029 plan left that design with open limits: it covered `bayan test` runs only (not
`--mutate` or golden runs), the driver could signal a reused group id, and nesting deeper than three levels was not
covered.

## Decision
1. **Whoever creates a group stops it.** The runtime keeps, per process, the list of process groups it created for
   timed children that it has not yet reaped. An entry is added when the child starts (signals blocked from before
   the spawn until the entry is written) and removed on every return path of the call that started it.
2. **Forward, wait, exit.** When a Bayān process receives SIGINT, SIGTERM, SIGHUP or SIGQUIT while that list is
   not empty, it sends
   the same signal to every listed group (SIGTERM for either signal to a worker `sh` group, below), waits until each
   leader is reaped and its group is empty, then exits by the signal it received (default action, so its own parent
   sees "killed by" that signal). The driver-only `runGroup` (an untimed child in a group of its own) adds its
   group to the same list. A child that has not exited by a grace period gets
   SIGKILL on its group first; the grace shrinks with depth (decision 2026-12-03-017).
   A process with an empty list keeps its signal behaviour as it is today.
3. **An inherited ignore stays.** If a forwarded signal was ignored when the process started (`nohup`, a background
   job of a non-interactive `sh`), the runtime does not install a handler for it. That signal is not forwarded.
4. **Linux: parent death.** On Linux the timed child also gets `PR_SET_PDEATHSIG` (SIGKILL), set in the child
   between `fork` and `exec`, so a parent killed with SIGKILL does not leave it running. It reaches the leader only,
   not the rest of its group, and the kernel clears it when the child execs a setuid program. This needs the fork
   path: `posix_spawnp` cannot set it, so on Linux a timed child is always forked.
5. **No record.** No pipe, no fixed file descriptor, no group list file and no environment variable carries group
   ids between processes. `BAYAN_TEST_PGRP_RECORD` stays unintroduced.
6. **Windows.** The runtime already puts each timed child in a Job Object closed on exit (`bayan-rt.c:3936-3990`);
   029 verifies it and adds no group-id variable (decision 2026-12-03-017 adds `BAYAN_INTERRUPT_DEPTH`).

## Why this over the record
- **All run kinds.** Ordinary runs, `bayan test`, `--mutate` and golden runs share the spawn code. The three runners
  that start a worker `sh` change one call each: `sh` starts in a group of its own through the driver-only
  `runGroup`, so the driver tracks it and forwards SIGTERM to it. SIGTERM, not SIGINT, because a non-interactive
  `sh` starts its background jobs (the workers) with SIGINT ignored. Today `golden.byn:1628` and `mutate.byn` start
  `sh` with plain `Io.run`, so a terminal SIGINT ends the driver and `sh` and leaves the workers running.
- **No reused ids.** A group is signalled only by the process that created it, and only while its leader is unreaped
  (a zombie leader still holds the id), so the id cannot have been reused. After the handler reaps the leader it
  only probes the group for emptiness, then stops. Every other path reaps the leader and removes its entry in one
  step with signals blocked (plan, *The list*).
- **No depth limit.** Each level forwards to the next; a Bayān program inside a non-Bayān child inside a test child
  is reached, because group-kill reaches every process still in that group.
- **Smaller.** No fd setup, no record parsing, no stop-drain-kill handler in the driver.
## Limits
- **macOS SIGKILL.** Without `PR_SET_PDEATHSIG`, a parent killed with SIGKILL leaves its timed children running
  until their own timeouts end; the same holds for a worker killed by the OOM killer. Linux reaches the leader only.
  Outside R6.
- **Grace across levels.** A parent's grace can end before a forwarding child kills a deeper process that ignores
  SIGTERM; resolved by decision 2026-12-03-017 (grace shrinks with depth).
- **Leftover members.** An entry goes when its leader is reaped in the normal course, so a process a timed child left running in its
  group (`sleep 100 &`) after the child exited is not forwarded to. POSIX only; the Windows job covers them.
  Outside R6.
- **Leaving the group.** A non-Bayān child that leaves its group (`setsid`, `sh -m`) is not reached. Outside R6, as
  before (029 Q2).
- **Behaviour change for every program.** Any Bayān program with a timed child running now forwards SIGINT,
  SIGTERM, SIGHUP and SIGQUIT to that child's group, waits for it, and exits by the signal. Before, the child kept running. This is
  runtime-internal, not a public signal API, and adds nothing spec 027 makes redundant. A forwarded SIGQUIT makes a
  timed child with the default action dump core where `ulimit -c` allows.

## Rejected
- The record over an inherited pipe (015 item 4): run-kind, reuse and depth limits above, and more code.
- (b) and (c) from the 2026-12-03 ask, extending the record to golden and mutation runs and to deeper nesting:
  each adds code to the record design that forwarding does not need.

## Consequences
- 029 R6 is rewritten: the record builtins, the driver's `installInterrupt` and "every other program's SIGINT
  behaviour is unchanged" go (`runGroup` stays, driver-only); R6
  states the forwarding for every Bayān program. Q2 keeps "leaving the group is outside R6"; Q3 (nested record)
  is answered by forwarding.
- The 029 plan's record pipe, fd 3/4/5 setup, `groups` file and stop-drain-kill handler are dropped; the driver
  still starts its worker script in its own group (now in golden and `--mutate` runs too), and forwarding sends that
  group SIGTERM.
- `work/todo.md` lines about `--mutate`/golden coverage, pid reuse, depth ≥4 and the record-only review findings
  close.
- Each changed runtime path gets a `run/` case or a runtime C test, per AGENTS.md.
