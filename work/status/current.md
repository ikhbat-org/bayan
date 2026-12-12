# Current

- **T25 — Release 0.5.2** (`work/tasklist.md`): release run 48763737433 failed in two jobs, so nothing was published.
  - `laws`: `nightly-modes` failed on 13 libc, 7 ownership and 2 directory cases. Writer `nm-052` is fixing them on `fix/052-nightly-modes` (branched off main 21015bf8e3).
  - `memory-gate (macos-15)`: `check` of src/driver peaked at 680 MB against a 680 MB bound. The bound is now 730 (29d2571242 on the same branch; local peaks 683/682/687 MB).
  - Next: PR to main, merge into dev. The owner re-cuts the v0.5.2 tag. Then install, board line, site/ docs PR.
- **T26 — Lawh's AppKit breaks**:
  - (a) fixed.
  - (b)/(c) options are in `docs/handoffs/2026-12-11-owner-decisions-pending.md` entry 2.
  - (d) `print` output lost at C `exit()`: writer `exit-flush` is fixing it on `fix/rt-exit-flush`.
- **T27 — L22 round 2** in ccc on `feat/l22-land-2` (brief `docs/handoffs/2026-12-11-1240-ccc-l22-land-2.md`). Dev takes no new code merges until it lands, except the two fix branches.
- Review d604c9157b..907c8c7a19: done, 0 confirmed (2 refuted); watermark advanced.
