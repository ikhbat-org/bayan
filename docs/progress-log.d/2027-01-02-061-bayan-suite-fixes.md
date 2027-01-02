---
date: 2027-01-02
title: "0.6.1: Fix pre-existing bayan suite failures and rebaseline selfhost-rss"
---

- `src/emitter/coverage.byn`: deduplicated generic struct method function counters by `span.start+span.length` instead of `orig` `FuncId`, eliminating duplicate entries across generic instantiations.
- `src/semantics/generics.byn`: reordered `BYN2725` help text to start with the verb `pass`.
- `docs/specs/011-self-hosted-emitter/011-c-inventory.md`: documented `src/emitter/cprint/split.byn` `__asm__` usage.
- Updated unit and golden test expectations (`coverage-t30h`, `coverage-t29`, `lowerexpr-t29`, `goldenexport`, `Stage2PassesAsManyJsonTestsAsTheCsCli`), refreshed `diag/` and `emit/` goldens (`604b2847a3`), and regenerated `bootstrap/bayan.c` (`f4dd1d05a0`).
- Rebaselined `scripts/release/selfhost-rss.sh` defaults for 0.6.x (Linux 2.7 GB, macOS 3.3 GB).
- Verified on `wp1`: 0 failures across `src/` unit tests, `lib/std/*`, and `tools/fuzz/region-gen.byn` (unit coverage: 91.79% lines, 82.17% branches, 97.57% functions).
