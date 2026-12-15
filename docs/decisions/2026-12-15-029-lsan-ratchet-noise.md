# 029 — LSan ratchet: run-to-run noise
Status: open
Date: 2026-12-15
Release: unscheduled (planned 0.5.6)
Sources: release dry runs 49496847035 and 49513038235 (leak-check job logs); `scripts/hardening/lsan-ratchet.tsv`; `work/todo.md` (LOW, PR #21 leak-check, 2026-12-14)

## Question
The `leak-check` release job fails on unchanged code because LSan byte counts drift between runs on the ubuntu-24.04
runner. Dry run 49513038235 (dev fb902facff) was over on 10 rows: 8 by 16–64 B (`channel-map-arena-reset` 218 → 282,
`l072-order-ref-slot-rehash` 208 → 272, `list-remove-owned` 96 → 128, …) and two memory-limit cases
(`memory-limit-env-over-baked_main`, `memory-set-limit-off`) at 210,763,792 B, against 152,043,536 B one run earlier (+39%).

## Options
- (a) Tolerance: a row passes when over its ratchet by at most max(64 B, 5%); the two memory-limit cases leave the byte
  ratchet (they fill memory on purpose). Real growth still fails; needs a branch, a test, a wp1 run.
- (b) Keep raising rows to each run's counts (done for 0.5.6, see below). Fast; the next run can drift again.
- (c) Find the nondeterministic leak first (repeated wp1 runs). Right long-term; hours or more.

Recommended: (a).

## Meanwhile
Option (b), as on 2026-12-14: branch `fix/lsan-rc21-rows` raises the 10 rows to the 49513038235 counts.
