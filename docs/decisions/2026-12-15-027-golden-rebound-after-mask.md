# 027 — CLI goldens: cut long output again after the path masks

Status: open
Date: 2026-12-15
Release: unscheduled
Sources: wp1 golden runs 2026-12-15 (clones `warm` and `prepush`); `src/driver/runtime.byn` `byn_capture_take`.

## Problem
`cli/SelfhostDriverStage2FormatTests/CorpusFormatsAsCliApp-2` and `SourcesFormatCheckAsCliApp-2` passed in one wp1 clone
(`~/code/warm`) and failed in another (`~/code/prepush`) on the same commit. Their stderr grew past 128 KiB with the BYN1093
goldens (`ba2f094008`). `goldenChild` runs the driver through `Io.run`, which keeps the first and last 64 KiB of raw output
around a `… N bytes omitted …` line (`byn_capture_take`); the clone path is masked to `{D}`/`<repo>` only afterwards
(`src/driver/goldenexport.byn`). So the cut point and N move with the path's length.

## Picked (implemented on `fix/golden-rebound-after-mask`, open for the owner to overturn)
After the masks, `goldenCliRebound` cuts again: the head keeps its whole lines within the first 32 KiB, the tail its whole
lines within the last 32 KiB, around a fixed `… output omitted …` line (no count). Path-free while the masks shrink a side by
less than 32 KiB (about 200 masked paths per 64 KiB in the format cases, so a path up to ~160 bytes longer than its tag).
The goldens holding the old marker are recorded again (frozen ones get a DIVERGENCES row).

## Rejected
- `whole: true` on the capture: CLI cases run in-process under a deadline, not in a killable child, so dropping the bound
  drops hang protection.
- Masking inside the runtime before the cut: the runtime does not know the test's masks.
- Shorter case output: changes what the case tests.
