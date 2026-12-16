# 030 — Arena release reverted; arena reassign leaks stay in 0.5.6
Status: open
Date: 2026-12-16
Release: unscheduled (known leak in 0.5.6; fix with unique Arena in 0.5.7)
Sources: leaks2-rt writer report (`tmp/memsafe/leaks2-rt2-report.txt`); Neon review of leaks2-rt (claim, tested by the writer); Q1317

## Question
Can `fix/leaks2-nonstring` release an `Arena` handle when the variable is reassigned or goes out of scope?

## Measured
- The rt writer added `ldArenaLocal` / `bynh_rel_arena`. Neon claimed five aliasing scenarios free an arena that another
  handle still uses. The writer tested all five: every one is REAL (use after free).
- Cause: `Arena` is not a unique handle (`isUniqueHandle` in `src/semantics/conversions.byn` omits `.arena`, Q1317), so a copy
  of the handle can outlive the original.
- The release was reverted. `runtime-handle-drop` cases (CancelSource) still leak 0 B.

## Decision taken (safer option, unattended)
Revert the arena release. Ship 0.5.6 with the arena reassign leak and list it in the release notes.

## Options for 0.5.7
- (a) Make `Arena` a unique handle (Q1317), then add the release. Breaks code that copies arenas; needs a diagnostic and a migration.
- (b) Keep arenas shared and add a reference count. Costs a word per arena and an atomic when shared across fibers.
- (c) Leave arenas as is: they are short-lived in practice. Leak stays.

Recommendation: (a), with the spec 033 `Text` work, since both need the same ownership check.
