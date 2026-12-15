# 026 — Build-speed fixes to 0.5.7; wave landing and sharded full runs

Status: decided 2026-12-15 (items 1–2); open (item 3, VM memory)
Date: 2026-12-15
Release: 0.5.7 (item 1); unscheduled (items 2–3)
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

## 3. Open: bayan-test01 memory
Neon: raise the VM to 16 GiB (`limits.memory`), cap at 14G with 8 jobs; ghosthive has about 28 GB available. At the
current ~7 GiB the VM runs 4 jobs. Owner's call.
