# Next

- **Build speedup** — first up immediately after `0.5.10` ships (missed 0.5.10; do not drop again).
- **CI fixes** from the audit — scheduled CI on `dev`, false alarms, nightlies, shard balance, macOS subset, plus the two CI flakes in `work/todo.md` (`src/driver/bounds.byn:1120` 100 MB stream RSS flake and `scripts/stdin-flags.test.sh` macOS pty `0x10000` flag) (missed 0.5.10; do not drop again).
- **Memory-gate audit follow-ups** (`work/digest/2026-12-28-memory-gate-audit.md`: `bayan lsp` per-message arena, `bayan-lsp` open-doc/`tooLargeKeys` caps, untimed `Io.run` memory accounting, T259 concurrency bounds) and Plan 062.
- **Deferred Waves 4.1–4.3** (Spec 029 T19–T24, Spec 027 L064/L065 & T255–T260, Spec 031 T15, Spec 015 T15p2b/T17, T239/T240, T217/T261/T262, Plan 021 T0/T2, Plan 028-hover T0).
- The two bugs Midad reported, first in `docs/bayan-roadmap.md` row 12.
