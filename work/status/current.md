# Current

- **T33 — Release 0.5.9** (`work/tasklist.md`): plan in `docs/plans/2026-12-25-061-release-059-roadmap.md`.

## Status (2026-12-29)

1. **Q1444 lambda/arena/callback/spawn UAF closure**: landed on `dev` (`fa3a268a64`), including the `lead-gem-neon-ciyb` fixes, the three `reviewer-gpt-rfhh` findings (`defer` exit writes, `loop`+`defer` convergence, `catch` `never` handler), `ref`/`out` generic callback-key invalidation, `switch` guard propagation, and `t25FreesStorage` cyclic-type stack-overflow guard (`laws / laws` SIGSEGV).
2. **Pre-push & hardening verification on `fa3a268a64`**:
   - ASan/LSan `leakshapes` + 10 new Q1444 `run/` cases on `wp1`: 56 passed, 0 failed, 0 bytes leaked (`rc=0`).
   - Fil-C gate on `wp1`: `rc=0`, 0 findings.
   - TSan gate on `wp1`: 0 findings across 85 threaded golden cases and 85 runtime tests (`child-start.c` verified `ok rc=0` under `setarch x86_64 -R`).
   - `wp1`: `std-naming-lints` ok, `result-cache` R22 4/4 passed, `bayan` test blocks passed, `parity`/`repo`/`runtime`/`docs` passed.
   - `wlt1` shard 2/2: 21,311 passed, 47 pending, 0 real failures (only the 13 root-permission `cli/` cases).
3. **Next**: push `dev`, run `bash scripts/release/ship.sh gates 0.5.9`, then `bash scripts/release/ship.sh cut 0.5.9`; stop before merging to `main` or tagging (owner's).

### Queue (post-0.5.9)

- Memory-leak release gate audit follow-ups (`work/digest/2026-12-28-memory-gate-audit.md`): `bayan lsp` per-message arena (`src/driver/lsp.byn:389-396`), `bayan-lsp` open-doc / `tooLargeKeys` caps, untimed `Io.run` memory accounting, T259 concurrency bounds.
- CI fixes from the audit (scheduled CI on `dev`, false alarms, nightlies, shard balance, macOS subset).
- Harf's B4 (Q1403, Q1406), B6, B1–B3, B5 (`work/todo.md`, "Harf asks"); plan 062 and the rest of the leak work.
