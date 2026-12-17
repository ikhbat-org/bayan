# Unattended Session Handoff — Bayān 0.5.7 Autonomous Tasklist

Status: in progress
Release: unscheduled (0.5.7 / 0.5.8 execution queue)
Sources: `docs/plans/2026-12-16-057-060-lawh-bayancc-filc-roadmap.md`, `docs/specs/034-bayan-cc/034-spec.md`, `docs/specs/036-leak-free-by-construction/036-spec.md`, `docs/specs/037-fast-mutation-engine/037-spec.md`, `docs/specs/038-ffi-callbacks-and-runloop/038-spec.md`

---

## Current State (2026-12-16)

- **Bayān `origin/dev`:** `39dd454e1e` (clean, 47/47 CI #264 green, all runtime/emitter leak fixes, Spec 036, `docs/bayan-architecture.md`, `scripts/dev.sh`, fast `pre-push.sh`, and `scripts/release/ship.sh` landed).
- **Active 0.5.7 prep worktree:** `.worktrees/feat-057-prep` on branch `feat/057-prep` (pushed to `origin/feat/057-prep`, currently holding: Fil-C wired into `ci.yml` + `release.yml`, Spec 037, Spec 038, `docs/plans/2026-12-16-057-060-lawh-bayancc-filc-roadmap.md`, and Spec 037 R5 `t13SortFastest` in `src/driver/mutate.byn`).
- **Sibling repos (clean feature branches ready to merge):**
  - Lawh (`/Users/sy/Developer/extrode.com/lawh`): `chore/dev-cli-and-parallel-build` (`9ef48bf`)
  - Midad (`/Users/sy/Developer/extrode.com/midad`): `chore/dev-cli-and-macos-installer` (`830dba9`)
- **Tooling rules:**
  - Always work in `.worktrees/feat-057-prep` (first rebase/merge `dev` into `feat/057-prep`).
  - Use `bash scripts/dev.sh build` (29.5s dirty `src/` rebuild, 0.51s clean hit).
  - Run `bash scripts/docs/check.sh` after any doc/spec change; keep expected golden files in a separate commit citing the code commit SHA (Spec 019 R14).
  - Update `docs/bayan-progress-log.md` at the end of the session.

---

## Autonomous Execution Queue (Execute T1 → T10 in Order, Unattended)

### T1 — Rebase/merge `dev` into `feat/057-prep` and parallelize `scripts/ci/script-tests.sh`
- **Goal:** Bring `39dd454e1e` (`dev`) into `feat/057-prep`, then parallelize `scripts/ci/script-tests.sh` with a bounded worker pool (`SCRIPT_TESTS_JOBS=${SCRIPT_TESTS_JOBS:-4}`) preserving deterministic ordered output and exit codes.
- **Files:** `scripts/ci/script-tests.sh`, `scripts/ci/script-tests.test.sh`
- **Verify:** `bash scripts/ci/script-tests.test.sh` + `bash scripts/ci/pre-push.test.sh` + time `bash scripts/ci/script-tests.sh quick` (target: < 45s vs ~180s).

### T2 — Spec 037 R1: Cross-platform native worker pool in `src/driver/mutate.byn`
- **Goal:** Replace `/bin/sh`-based `t13Workers` in `src/driver/mutate.byn` with native process spawning (or Spec 027 `scope` + `spawn`) so `bayan mutate --jobs N` works identically on **Windows, macOS, and Linux** (remove the `Windows has no sh` degradation).
- **Files:** `src/driver/mutate.byn`, `src/driver/mutate.test.byn`
- **Verify:** `bayan check --package src src/driver`, mutate unit tests pass.

### T3 — Spec 037 R3: `--since <ref>` and `--changed` git-diff mutation scoping
- **Goal:** Add `--since <git-ref>` and `--changed` flags to `bayan test --mutate` in `src/driver/` so only `.byn` files touched in the git diff are mutated (pass non-changed files into `emitter.buildSchema`'s `skipFiles` list).
- **Files:** `src/driver/mutate.byn`, `src/driver/commands.byn` (or CLI parser), `src/driver/mutate.test.byn`
- **Verify:** Unit test + CLI test on a 1-file change completes in < 5s.

### T4 — Spec 037 R4: Content-hashed mutant result cache (Spec 020 integration)
- **Goal:** Cache per-mutant outcomes keyed on `sha256(compiler_version, site_key, covering_test_hashes)` under `$BAYAN_CACHE/mutate/`; respect `--no-cache` and `BAYAN_RESULT_CACHE=off`.
- **Files:** `src/driver/mutate.byn`, `src/driver/cache.byn`, `src/driver/mutate.test.byn`
- **Verify:** Second run with no edits hits cache in < 1s; `--no-cache` bypasses.

### T5 — Spec 036 Phase 1 (R1 & R3): Unified runtime-handle recursive drops + `Owned<dyn I>` param drops + error-union payload drops
- **Goal:** Close the remaining deterministic emitter leaks:
  1. `CancelSource` inside structs moved to `spawn` (48 B leak reported by Lawh).
  2. `Owned<dyn I>` parameters dropped at function exit.
  3. Error-union payload storage released on scope exit / reassignment.
- **Files:** `src/emitter/cprint/types.byn`, `src/emitter/cprint/func.byn`, `src/emitter/lower*.byn`, new `tests/cases/run/` cases
- **Verify:** `bash scripts/dev.sh leaks <new-case.byn>` reports **0 leaks** under macOS `leaks --atExit`.

### T6 — Spec 034 Phase A: `bayan cc` unified C & Objective-C driver
- **Goal:** Implement `bayan cc <args>` in `src/driver/cc.byn` sharing `bayan build`'s target table (`--target <bayan-target>`), mode flags (`--mode debug|safe|fast`), and compiler discovery order; support `.c` and `.m` (Objective-C) inputs; update `bayan doctor` (R4).
- **Files:** `src/driver/cc.byn`, `src/driver/doctor.byn`, `src/driver/main.byn`, CLI tests + `diag/` case for unknown target (R2, R6, R8).
- **Verify:** `bayan cc glue.c --target linux-x64 -c` and `bayan cc glue.m --target macos-arm64 -c` succeed; unknown target prints known targets.

### T7 — Spec 031: `comptime if Target.os` (unblocks Lawh single-module `kit.platform`)
- **Goal:** Implement `comptime if Target.os is .macos` / `.windows` / `.linux` for top-level items and statements per `docs/specs/031-comptime-if-target/031-spec.md`.
- **Files:** `src/parser/`, `src/semantics/`, `src/emitter/`, `tests/cases/run/` + `tests/cases/diag/`
- **Verify:** Cross-build a module containing macOS `@link(framework: "AppKit")` inside `comptime if Target.os is .macos` for `--target linux-x64` without linker errors.

### T8 — Spec 038 Phase 1 (R1–R3): FFI `std.ffi.Registry<T>`, `unsafe` `p.value` deref, `@exportC` panic barrier
- **Goal:** Unblock Lawh P8 (`drawRect:` live-resize redraw & IME callbacks).
- **Files:** `lib/std/ffi.byn`, `src/semantics/`, `src/emitter/cprint/`, `tests/cases/run/`
- **Verify:** `run/` test registering a struct in `Registry<T>`, passing handle through C, invoking `@exportC` callback, dereferencing `p.value` in `unsafe`, 0 leaks.

### T9 — Self-hosted build speedup: per-module C emission + `.o` cache + Spec 027 parallel `.c → .o` pool
- **Goal:** Split monolithic C emission in `bayan build` into per-module `.c` units with content-hashed `.o` caching and parallel compilation via Spec 027 fibers.
- **Verify:** Measure incremental `src/` rebuild time before vs after (target: 29.5s → < 5s).

### T10 — Full verification & CI dispatch on `feat/057-prep`
- Regenerate `src/driver/runtime.byn` + `bootstrap/bayan.c` via `bash scripts/dev.sh regen-bootstrap`.
- Run `bash scripts/ci/bootstrap-check.sh`, `bash scripts/docs/check.sh`, `bash scripts/hardening/filc.test.sh`, `bash scripts/release/release-workflow.test.sh`.
- Push `feat/057-prep` and dispatch `gh workflow run ci.yml --ref feat/057-prep`.
- Update `docs/bayan-progress-log.md`.
