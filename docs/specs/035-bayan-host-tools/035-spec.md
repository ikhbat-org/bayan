# 035 — Host build tools in Bayān
Status: draft
Created: 2026-12-15
Release: unscheduled (planned 0.5.7)
Sources: `scripts/hosts/`; owner 2026-12-15 (pure Bayān tooling, shell only where impossible); `docs/handoffs/2026-12-15-1320-056-push.md`

## Problem
The process that runs builds and tests on the test hosts (wp1, wlt1, bayan-test01) was written as shell scripts on
2026-12-15 (`scripts/hosts/`: env-check, install-zig, run, in-clone, fan-suite, lib, hosts.conf). The owner's rule, the
same day: the product is pure Bayān (dogfooding), with shell only where Bayān cannot run yet — installing or downloading
zig or Bayān on a new machine, and the check that runs before the first compiler build. The shell scripts are the
known-good process for 0.5.6; for 0.5.7 they are replaced by Bayān programs and retired. Writing them in Bayān also tests
the language on real tooling: child processes, parallel children, files, environment, exit codes.

## Goals
- Every step the shell scripts do today has a Bayān program that does the same, with the same flags, result lines and exit
  codes; callers change only the command name (`bash scripts/bayan-tool.sh hosts run|fan` for `run.sh`/`fan-suite.sh`).
- The Bayān programs are proven equal to the shell scripts before the shell scripts are removed: the same steps on the same
  commit on each host give the same results. A difference is a defect in the port, never in the process.
- Shell remains only for the stated exceptions, each saying which exception it is.
- Gaps found in Bayān or its std while porting are recorded as questions or todo lines, not worked around silently.

## Non-goals
- Changing what the process does (steps, order, caps, which suite part runs where). Process changes go to the shell scripts
  first, until this port lands.
- Porting `scripts/test.sh`, `scripts/bootstrap-build.sh`, `scripts/ci/*` or `scripts/selfhost/land.sh` (spec 015 and later
  work; this spec only ports `scripts/hosts/`).
- Windows-native hosts (all three hosts run Linux; the driver runs on macOS).
- New hosts, a bayan-test02, or a different transport.

## User stories
- As the owner, I want the build and test process written in Bayān, so the product dogfoods its own language.
- As the agent running a wave, I want the same flags I use today under one new command name (`bash scripts/bayan-tool.sh
  hosts run|fan`), so the switch changes only that name in how I work.
- As the person debugging a failure, I want to know the process was proven equal before the switch, so a new failure points
  at the code under test, not at the tooling.

## Requirements
- R1 Shell is kept only for: installing zig, building the pinned Bayān compiler from the C seed (the existing
  `bayan-tool.sh` / `pinned-bayan.sh`), and the environment check that runs before that build. Each kept shell file names
  its exception in its header.
- R2 A host can be prepared from nothing by one command: install zig, check the environment; afterwards every other step
  runs as a Bayān program on the host, built from the clone's C seed.
- R3 The driver side (one step on one host; the full suite on all hosts at once) is a Bayān program run on the working
  machine as `bash scripts/bayan-tool.sh hosts run|fan`, with the same flags, defaults from `hosts.conf` and exit codes as
  `run.sh` and `fan-suite.sh`. The `result <step> rc=<n> <s>s` line, the `changes:` line and fan-suite's per-host and total
  lines match exactly; message prefixes (`run.sh:`, `in-clone:`) may change to the program's name.
- R4 The host side (check, setup, suite, golden, regen, prepush) is a Bayān program with the same order and refusals as
  `in-clone.sh`: environment check first and exit 2 before anything builds; one run per clone at a time, the clone locked
  before its first change (git fetch, checkout, moving stale files) and the lock released by the system if the program dies
  (no lock left behind by a crash); the commit guard;
  the memory cap on the step; the run's zig caches removed at the end unless asked to keep them; the last line
  `result <step> rc=<n> <s>s`.
- R5 Fail fast is kept: any missing tool, wrong zig version, missing cap, low disk or low memory stops the run with exit 2
  and one line naming what is missing, before any build or test.
- R6 The fan-out runs the hosts at the same time and reports per host and in total as today; a host failing does not stop
  the others.
- R7 Memory: no program holds a child's whole output in memory; child output goes to log files, and only counts and failed
  lines are printed (AGENTS.md script-output rule, `docs/memory-leaks.md`). Each program runs within a fixed memory bound
  regardless of how long the suite runs.
- R8 Tests: each Bayān program has tests that cover what `scripts/hosts/hosts.test.sh` covers today, run without reaching a
  host, and are each shown to fail when the code they cover is broken.
- R9 Parity: before the shell scripts are retired, each step (check, setup, suite, golden, regen, prepush) is run with both
  versions on the same commit on each host it runs on, and the results match: same exit code, same result line apart from
  time, same pass and fail counts, same files changed in the worktree for golden and regen.
- R10 Retirement: once parity holds, the shell versions of the ported parts are removed in one change, and every reference
  to them (AGENTS.md, docs, other scripts, memory notes) points at the Bayān programs.
- R11 Bayān gaps met during the port (a missing std call, a compiler bug) are each written down as a question or todo line
  with a reduced example; the port may wait on them but may not hide them behind a shell call. A crash-safe exclusive file
  lock (as `flock`) is one such need: if std lacks it, it is added to std, not replaced by a lock directory.
- R12 Values that reach a remote command line (host, clone, bundle, mem, jobs, disk, step arguments, and step arguments
  read from `hosts.conf`) pass one character allowlist; text read back from a remote command has `\r` removed before it is
  parsed.

## Acceptance criteria
- R2: on a host with no zig, the one setup command ends with the environment check passing; a second run changes
  nothing; the first Bayān step after it builds the pinned compiler and runs.
- R3/R4: given the same arguments, the Bayān and shell versions print the same `result`, `changes:` and fan-suite total
  lines (apart from times) and exit with the same code, including every usage error and refusal `hosts.test.sh` checks.
- R4: given a run killed mid-step, when the next run on that clone starts, then it takes the lock without a manual step.
- R12: given a step argument or `hosts.conf` value holding a space, quote, `;` or `$`, the run exits 2 before any ssh; given
  remote output with `\r\n` line ends, the result line parses as with `\n`.
- R5: given a host whose zig is the wrong version, when any step starts, then it exits 2 naming the version, and no build
  starts.
- R6: given one host unreachable, when the fan-out runs, then the other hosts finish and the total is FAIL naming that host.
- R9: a parity table per host and step, checked into the spec folder, with both results side by side; every row matches.
- R10: after retirement, no file in the repo names a removed shell script.

## Law candidates
- For every step and every host, the step's last line is `result <step> rc=<n> <s>s`, and the program's exit code is `n`
  (or 2 for a usage, environment or transport failure that comes before the step).
- For every run, nothing is built or tested before the environment check has passed.

## Open questions
- None. Settled in the plan: Bayān reaches a host by building the pinned compiler from the C seed (no release download);
  a missing std lock is a gap recorded per R11, checked in task T1. Reviewed by Neon 2026-12-15 (approved after the
  fixes now in R3, R4, R11, R12 and the plan).
