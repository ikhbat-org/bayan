# Current

- **0.5.11-dev stabilization** (`work/reports/2027-01-01-goal-before-after-matrix.md`): post-`v0.5.10` CI, build, test-flake, coverage/mutation, and Spec 027 async-tail sweep.

## Status (2027-01-01)

1. **`v0.5.10` released & installed**: published at `v0.5.10` (PR #29 `f400773c01`, `release.yml` run `53061252435`), installed locally (`bayan 0.5.10`), and `dev` advanced to `0.5.11-dev` (`58a51d0f41`).
2. **Waves 1–5 landed on `dev` (`594c7e9848`, `2535dbe346`)**:
   - **Wave 1 (Nightly CI & Issue #19)**: `src/semantics/deps.byn` metadata-only `Fs.info`, `tools/selfhost/result-cache.byn` `<top>/.git` stat excuse, `result-cache-nightly.yml` alert & `zig` path guards, `bench/baseline.sh` `memoryLimit: "16G"` (`wlt1` `rc=0 467s`), `bench-nightly.yml` log upload.
   - **Wave 2 (CI Dedup & Spec 039 `T6.3`)**: `authors.yml` restricted to `[dev, main]`, `release.yml` split `build-linux-x64` so `docs` depends only on Linux x64, `src/driver/goldencache.byn` (`golden-v2`) extended to exported kinds.
   - **Wave 3 (CI/Test Flakes)**: `runtime/tests/interrupt.c` + `src/driver/test-interrupt.test.byn` deterministic ack/PID cleanup, `tools/selfhost/result-canary.byn` per-run scratch isolation (`--jobs 3` 3/3 pass), stale `work/todo.md` flakes pruned.
   - **Wave 4 (Coverage & Mutation)**: `mutate-batch.sh` / `mutate-nightly.sh` / `mutation.yml` fixes + `land.sh` coverage-drop guard; `mutate-batch.test.sh` `PASS` on `wlt1` (`154s`); live `src/lexer/source.byn` mutation baseline (`266 killed / 40 survived / 17 timeout`, baseline `0.5046`) recorded in `tests/quality-baseline.json`.
   - **Wave 5 (Spec 027 Async Tail)**: `BYN6206` `out` wording, `byn_scope_cancel_child` self-worker inbox drain + `w->canceling` guard + `runtime/tests/worker-inbox.c`, `bayan build` `#!` `oneIoWorker`, §13 doc sync, `wlt1` bootstrap regen (`bf7ccaaba3`).
3. **Full suite verification on `wp1`**: BEFORE baseline at `58a51d0f41` passed (`rc=0 5490s`); AFTER verification at `2535dbe346` recorded in `work/reports/2027-01-01-goal-before-after-matrix.md`.

### Open / Owner Decisions

- **`OD5` (`bench-nightly.yml` alloc stats)**: `bench/baseline.sh` now exits `0` (`467s`), though `BYN_ALLOC_STATS` build logs a warning (`alloc columns NA`); decide whether to fix `BYN_ALLOC_STATS` build or rebaseline alloc thresholds.
- **`OD3` (Spec 039 `T6.4`)**: gated on owner decision.
- **Coordination board**: add 1-line `v0.5.10` published FYI to `~/Developer/ikhbat.org/coordination.md` (blocked by workspace boundary hook).
- **Queue**: memory-leak audit follow-ups (`bayan lsp` per-message arena, `bayan-lsp` caps, untimed `Io.run` accounting, T259 concurrency bounds), Harf asks (`B1`–`B6`).
