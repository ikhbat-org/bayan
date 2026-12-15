# 026 — Build-speed fixes to 0.5.7; wave landing and sharded full runs

Status: decided 2026-12-15
Date: 2026-12-15
Release: unscheduled (item 1 aimed at 0.5.7)
Sources: owner 2026-12-15; Neon round 2 (neon-think1, `tmp/memsafe/owner-asks/answer-speed-round2.md`, not tracked);
round 1 and the audit: plan 037 (`docs/plans/2026-12-15-037-build-speed-fixes-0345.md`).

## 1. Fixes 6, 1, 2, 8 go into 0.5.7 (owner)
0.5.6 keeps fixes 0, 3, 4, 5 (merged, plan 037). Order for 0.5.7, confirmed by Neon: 6 (`llm-eval` shares the build
cache), 1 (parallel script tests), 2 (parallel `bayan test` packages under the memory ceiling), 8 (`--package` cache key
without the root path). The fix 7 spec (split the emitted C into per-module files) starts right after fix 2 merges, so
fix 7 can be built at the start of 0.5.8. Measure first: if `llm-eval` is not the slowest script test, fix 1 goes
before fix 6.

## 2. Landing: waves, sharded full runs (owner asked; renews the 12-12 decisions)
Per-branch landing cost about 2–2.5 h after the code was done (regen 10–20 min, wp1 suite 2705–6103 s, pre-push 930 s),
and branches queued behind one 12G suite. Neon's ranked gains, all process and hosts, not compiler work:
1. Wave landing: 2–4 finished branches merged `--no-ff` onto a wave branch off `dev`, one `bayan.c` regen, one full
   suite; green → `dev` fast-forwards to the wave, keeping one `--no-ff` merge per feature. Red → read the failing test
   names first; if unclear, bisect over the wave's merges (at most two runs), drop the branch, regen, rerun.
2. Fan-out full runs fixed: wp1 on its Linux disk (never `/mnt/c`), every host under a memory cap, bayan-test01 used.
3. Pre-push skips its quick suite when `test.sh` passed on the same tree; commit-range checks still run.
4. One zig cache per host with pruning and a 30 GB disk check before each run.
5. Later: the `test.sh` result cache (medium risk of stale greens).

## 3. bayan-test01 memory (closed)
The VM already has 16 GiB. A second VM (bayan-test02) does not fit: ghosthive has about 27 GB available and 16 cores.

## 4. Build process is scripted (owner, 2026-12-15)
- Every build or test step on a host runs through the committed scripts in `scripts/hosts/` (`run.sh` for one host,
  `fan-suite.sh` for the sharded full run), with the parts that vary passed as flags. A change to the process is a change
  to those scripts, committed and reviewed, never a one-off script.
- Environment check first, fail fast: `env-check.sh` checks the pinned zig version, C compiler, disk and memory before
  anything builds; `test.sh` and `bootstrap-build.sh` check zig too. zig is installed and on PATH on every host
  (`install-zig.sh`).
- The zig cache is per clone and removed after each run.
- Neon reviewed the scripts (APPROVED AFTER FIXES, all applied).

## 5. Pure Bayān tooling (owner, 2026-12-15)
The product is Bayān only; shell only where Bayān cannot run yet (installing zig, building the pinned compiler from the C
seed, the environment check before that build). The shell scripts of item 4 are the 0.5.6 baseline; spec 035
(`docs/specs/035-bayan-host-tools/`) ports them to Bayān for 0.5.7 with a parity check, then retires them.
