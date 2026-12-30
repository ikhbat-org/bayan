# 2026-12-30: Wave 2.4 — Safety Small Wins

Implemented Wave 2.4 from `docs/plans/2026-12-29-063-release-0510-roadmap.md` on branch `feat/wave-24-safety-small-wins`:

- **Spec 032 (R2, R1, R10, R12):**
  - **R2:** Documented the checker exemption policy in `docs/bayan-contributing.md` (no new checker rule or exemption added on request; rewrite the program or open a spec question with a counterexample).
  - **R1:** Added `BYN8901` (`needlessUnsafe`, Warning per Spec 032 OQ1 and allocated in `89xx` per Spec 038 R6 via new `890` group in `scripts/docs/data/diagnostic-groups.tsv`) with a machine-applicable fix-it removing the `unsafe because` wrapper while preserving its body (`src/semantics/{codes,ctx,typeresolve,express2,binder2,binder3}.byn`, `docs/diagnostics/BYN8901.md`, `docs/DIAGNOSTICS.md`, `src/driver/diagdocs.byn`, `tests/cases/diag/needless-unsafe.{byn,diag}`).
  - **R10:** Added `scripts/hardening/nonnull-o2.sh` compiling emitted C of non-null trap cases at `-O2` under both `clang` and `gcc` in `safe` and `fast` modes (`16 passed, 0 failed`).
  - **R12:** Ran a throwaway-branch checker-exemption audit on `wp1` across `src/driver`, `lib/std/*`, and 989 single-file `tests/cases/run/*.byn` cases and recorded all 8 exemptions (`7 KEEP`, `1 SHRINK`, `0 REMOVE`) in `docs/audits/2026-12-30-spec-032-r12-exemption-audit.md`.
- **Spec 036 R5 (`t68Writable` audit):** Audited all 15 `HandleKind` variants, `BuiltinKind` value types, and `.unionType` in `src/semantics/region2.byn` (delegated from `src/emitter/cprint/fiber.byn`): added `t68Shape` check for `.mutex`/`.asyncMutex`, explicit writable handling for `.mutexGuard`/`.asyncMutexGuard`/`.reserved`/`.registration`, recursive `.arc` check, immutable value builtins `.uptime`/`.symbol`, and `.unionType` field walk; covered by `src/emitter/cprint/fiber-t29.test.byn` and `tests/cases/run/fiber-own-arena-handles.{byn,stdout}`.
- **Plan 015 LOWs:** Bounded frontend compile/lower/emit lifetime in `Arena` before `t9Build` in `src/driver/{test,mutate,dist}.byn` (via pre-arena `StrBuf` `T15Span` pool), documented `--emit-c` intentionally staying in `General` (`src/driver/build.byn`), and added a `t42SummaryInArena` `c.sink >= 0` + `General` churn test in `src/semantics/region-t29.test.byn`.
- **Plan 020 (steps 9 & 11):** Added emitted-C linter `tools/clint.byn` + `scripts/hardening/clint.test.sh` (checking `#line` hygiene, trap/bounds form, `__builtin_unreachable`, and C11 denylist with string/comment stripping), and implemented `--sanitize [address|undefined|thread|leak,...]` on `build`/`run`/`test` and `BAYAN_CFLAGS_EXTRA` in `src/driver/{cc,cache,build,test,mutate}.byn` with full cache-key isolation (`cc-t29.test.byn`).
- **Plan 006 W1:** Audited all 296 `runtime/libc-uses.txt` symbols in `docs/security/runtime-libc-audit.md` (with Zig `0.17.0` / musl `1.2.5` / Windows UCRT pin), added `scripts/ci/runtime-libc-audit.test.sh` (registered in `scripts/ci/script-tests.sh`), rejected interior NUL in `byn_env_get`, tightened `errno` and `clock_gettime`/`QueryPerformanceCounter` checks in `runtime/bayan-rt.c`, added Bayān surface comment on `byn_map_find` in `runtime/bayan-rt.h`, synced `src/driver/runtime.byn`, and added `tests/cases/run/runtime-{interior-nul,errno-and-env}.{byn,stdout}`.
- **Bootstrap & goldens:** Updated expected golden files + `tests/cases/FREEZE.tsv` in a dedicated commit (`e8ad944`, 58,328 rows) and regenerated `bootstrap/{bayan.c,bayan-rt.c,bayan-rt.h}` on `wp1` (`51ccccecf8`).

Verification (`wp1` under `systemd-run` 4G cap + local gates):
- `suite --only bayan`: `test: all passed` (510s).
- `golden diag/ run/fiber-own-arena-handles run/runtime-interior-nul run/runtime-errno-and-env emit/`: 1,641 passed, 0 failed, 1 pending.
- `runtime/tests/run.sh`: 85 ok, 0 failed, 17 skipped.
- `scripts/ci/diagnostic-codes.test.sh`: ok (481 codes, 481 docs).
- `scripts/hardening/nonnull-o2.sh --require-both`: 16 passed, 0 failed (`clang` + `gcc` at `-O2`, `safe` + `fast`).
- `scripts/hardening/clint.test.sh`: ok (clean emitted C, string/comment exemption, 4 violation rules).
- `bayan run --sanitize=address,undefined` and `BAYAN_CFLAGS_EXTRA` smoke on `wp1`: pass.
- `scripts/docs/check.sh`, `scripts/ci/diagnostic-map.test.sh`, `scripts/ci/runtime-libc-audit.test.sh` (296 symbols), `scripts/ci/bash32-parse.test.sh`, `scripts/ci/golden-commit-check.sh`: all pass.
