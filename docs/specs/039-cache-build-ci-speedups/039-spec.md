# 039 — Cache, Build, and CI Speedups
Status: draft
Created: 2026-12-29
Release: unscheduled
Sources: `docs/audits/2026-12-27-release-time-and-ci-failures.md`; live `0.5.9-rc` runs (`52436903372`, `52450684861`, `52450688907`, 2026-12-29); `docs/design/2026-12-19-*.md`; `docs/plans/2026-12-03-024-ci-speedups.md`; `docs/plans/2026-12-03-026-build-cache-key.md`; `docs/plans/2026-12-05-029-self-hosted-runners.md`; `docs/decisions/2026-12-15-026-build-speed-057-wave-landing.md`; `docs/specs/020-test-result-cache/020-spec.md`

## Problem
Release validation, pull-request CI, remote host offloads, and local compiler rebuilds spend most of their wall-clock and runner time on avoidable redundancy, uncached toolchains, uneven sharding, and serial execution:

- **CI waste and queue starvation (December 2026 audit).** Across 103 `ci.yml` and 72 `release.yml` runs, jobs consumed 1,715 runner-hours, with 64% (1,096 hours) spent on non-green runs. GitHub Free caps concurrency at 20 hosted jobs and 5 macOS jobs. One `ci.yml` run schedules 14–15 macOS jobs (1 compiler, 12 golden shards, 1 `other`, and 1 `slow` on push/dispatch), forcing three macOS waves, a 29-minute median macOS queue wait (85 min max), and 135 macOS no-runner cancellations in one month.
- **Release-pipeline 5-run redundancy.** Across a single release (`ship.sh gates` → `cut` → `dry-run` → `merge-release` → `tag`), the current pipeline executes **5 overlapping verification passes (~173 GitHub Actions jobs, 54 macOS jobs, plus ~63 min on `bt01`)** on the same release tree:
  1. `ship.sh gates` on `dev`: dispatches `ci.yml` (47 jobs / 15 macOS) + `release.yml` (16 jobs / 3 macOS).
  2. `ship.sh cut`: runs mandatory `scripts/release/preflight.sh --host bt01` (~63 min across `memory-gate`, `nightly-modes`, and `laws`).
  3. `ship.sh dry-run` PR (`release/X.Y.Z` → `main`): triggers `ci.yml` + `release.yml` again (63 jobs / 18 macOS).
  4. `ship.sh merge-release` merge to `main`: triggers `ci.yml` on `push: branches: [main]` (47 jobs / 15 macOS) on the exact tree the PR already passed.
  5. `ship.sh tag` (`vX.Y.Z`): triggers `release.yml` on `push: tags: ['v*']`; only `laws` reuses the dry run by tree hash (`laws-reuse`), while `memory-gate` (×2), `leak-check`, `filc`, `editor-gate`, `ddc`, `docs`, and all 6 `build` targets re-run.
- **Release critical path and redundant compiler builds (`0.5.9-rc`, 2026-12-29).** In `release.yml` (`52436903372` / `52450684861`):
  - `laws / laws` ran **5,608 s (~93 min)** because `scripts/ci/nightly-modes.sh` and the `for f` loop in `scripts/selfhost/pre-push-laws.sh` run sequentially on one runner with zero zig or stage-1 caching.
  - `memory-gate (macos-15)` took **1,913 s (32 min)**; `memory-gate (ubuntu-24.04)` took **1,501–1,548 s (25–26 min)**; `ddc / reexport` **1,235 s (20.5 min)**; `filc` **904–1,147 s (15–19 min)**; `build` across 6 targets **307–829 s (5–14 min)**; `leak-check` **615 s (10 min)**; `ddc / ddc` **275–394 s (4.5–6.5 min)**; `editor-gate` **176–219 s (3–3.5 min)**.
  - One `release.yml` run performs **6–8 redundant stage-0+1 compiler builds** (`build`, `memory-gate`, `leak-check`, `filc`, `editor-gate`, `laws` on Linux; `build` and `memory-gate` on macOS) and uses **zero `actions/cache`** for zig, `zig-global`, the `.NET` SDK or NuGet (`ddc.yml`), or npm (`editor-gate.yml`). `result-cache-nightly.yml` performs **10 uncached compiler builds** (4 `verify-golden`, 1 `verify-others`, 5 `record` slices).
- **`ci.yml` skew and structural waste (`52450688907`, 2026-12-29).** `linux-x64 slow script tests` took **1,994 s (33 min)**; `linux-x64 golden 1..12` spanned **1,033–1,965 s** (~1.9× skew); `win-x64 golden 1..12` spanned **1,150–1,869 s** (~1.6× skew); `compiler-osx-arm64` took **401 s**. `site` rebuilds stage-0+1 from scratch instead of downloading `compiler-linux-x64`; `other` waits on `[compiler-linux-x64, compiler-osx-arm64]`, blocking Linux on macOS; `windows-known-failures` occupies a `windows-latest` runner to execute a pure-Python stdlib script (`scripts/ci/known-failures.py`); and `zig-global` shares one cache key between `compiler-*` (host builds) and test jobs (cross-target CRT/libc builds).
- **Remote host and pre-push friction.** A `wp1` remote `pre-push` takes **441 s (7.4 min)**. `scripts/hosts/run.sh` builds a full-history `git bundle` on every call; `scripts/hosts/in-clone.sh` deletes the entire 4 GB `~/code/.hosts/zig-cache` (and 8 GB `tmp/zig-local`) via `rm -rf` on threshold breach instead of LRU trimming, and `prepush` fetches `origin` `dev`/`main` unconditionally.
- **Local and worktree rebuild latency.** `scripts/dev.sh`, `scripts/bootstrap-build.sh`, and `scripts/test.sh` pass three incompatible keys to `scripts/stage1-cache.sh`, which stores entries under per-worktree `tmp/stage1-cache` rather than `<git-common-dir>`. `scripts/bootstrap-build.sh` compiles stage-0 at `-O1` (354 s on `zig cc` vs 62 s at `-O0` on the 22 MB C file). `--split-c` (`src/driver/cache.byn` `t9CompileSplit`) compiles missed `.c` units serially and busts unit caches on global literal, file, and error numbering. `t5ProjectHolds` (`src/driver/build.byn`) hashes the source tree twice, `projectKey` embeds the root path (Decision 026 item 8), and `evals/llm` shares no build cache (Decision 026 item 6).
- **Golden front-end cost.** Measured on `wlt1` (`docs/design/2026-12-19-test-time-budget.md`), the Bayān compiler front end is **80%** of cold golden case time (C compile 18%, link 1.3%, run 1%); `emit-c` is **95%** of case time (7,800 cases at ~0.64 s each); 14 whole-compiler `emit-c` cases take **156–202 s** and **1.3–2.5 GB RAM** each. Removing the double prebuild pass saved 48% warm on `wlt1`, yet CI shard medians barely moved (22.2 → 21.2 min) after `BAYAN_VERIFY_OWNERSHIP=1` turned on the same day, and the two costs remain unmeasured apart. Local `src/driver/goldencache.byn` skips exported kinds.

This spec consolidates open speedup work from Plan 024 (steps 2–4), Plan 026 (single-pass buffer hash), Plan 029 (self-hosted runners), Spec 020 (nightly workflow separation and build reuse), Decision 026 (items 6 and 8), and the 2026-12-19 design snapshots into one phased program.

## Goals
- Eliminate false-alarm CI failures and zero-risk redundant work before changing scheduling or compiler caching.
- Collapse the 5-pass release pipeline (~173 GitHub Actions jobs, 54 macOS jobs, plus ~63 min on `bt01`) into 1 authoritative verification pass (`release/X.Y.Z` → `main` PR) + 1 lean tag-packaging pass (~18 macOS jobs, ~70% CI reduction) with zero weakened gates.
- Cut `release.yml` wall-clock time from ~93 min to <= 35 min and remove redundant compiler/toolchain rebuilds across `release.yml` and all nightly workflows without weakening any gate.
- Cut `ci.yml` wall-clock time from ~75–86 min (often 110+ min with retries) to <= 35–45 min by balancing shards by measured time, reducing macOS golden shards to fit the 5-slot cap in one wave, and skipping code suites on docs-only PRs.
- Cut local incremental compiler builds and cross-worktree stage-1 lookups to seconds through `--split-c` Phase 2 (parallel unit compile + content-hashed globals), unified `<git-common-dir>` stage-1 caching, and faster stage-0 compilation.
- Cut remote host `run.sh` / `pre-push` overhead by replacing full-history bundles and cliff-edge `rm -rf` cache wipes with incremental transfers and LRU trimming.
- Measure and reduce golden front-end execution time while preserving soundness and local-only cache boundaries.

## Non-goals & Invariants
- **Spec 020 R13 (hard invariant).** Never reuse test results on release gates, enacted law proofs, nightly full tiers, `pre-push`, or `main` merges. Toolchain caching (`zig`, `zig-global`, `.NET` SDK, NuGet, npm), stage-1 compiler binary artifacts built from the exact commit under test, and sharding/parallelism are allowed; per-case test-result reuse (`BAYAN_RESULT_CACHE`) on R13 gates is forbidden. Exact-tree tag reuse in R24 (`gates-reuse`) verifies an uncached (`BAYAN_RESULT_CACHE=off`) green `release.yml` dry run for the exact `HEAD^{tree}`, extending the existing `laws-reuse` and `ship.sh tag` invariant without enabling per-case test-result caching.
- **No weakened release gates.** Every check required by `release.yml` (`build`, `memory-gate`, `leak-check`, `filc`, `editor-gate`, `laws`, `ddc`, `docs`) runs the same checks over the same corpus on the exact tree being released (unless an explicit Owner Decision below modifies a gate).
- **Stage-2 release purity.** Shipped Linux binaries (`bayan` and `bayan-lsp`) continue to be built at stage 2 with the glibc 2.28 C compiler (`scripts/release/glibc-cc.sh`) and checked with `scripts/release/glibc-check.sh`. Stage-1 artifacts shared inside `release.yml` are build/test drivers only, built from the exact commit under test.
- **`mb1` memory safety.** No phase adds heavy suites, golden runs, or unbounded probes on `mb1` (macOS working machine). Heavy measurements and verifications run on `wp1`, `wlt1`, or `bayan-test01` under `systemd-run --user --scope -p MemoryMax=...`.
- **Public-repo runner security.** Any self-hosted runner work (Plan 029, contingent on Owner Decision OD2) never runs pull requests from forks, enforces ephemeral isolated accounts, and keeps a hosted fallback switch (`BAYAN_RUNNERS`).
- **Out of scope.** Replacing LLD with `mold` (link is 1.3% of golden time), raising `goldencache.byn` capacity without fixing front-end invalidation, or changing the language semantics/runtime outside driver caching and emitter split mode.

## Phases & Requirements

### Phase 1 — CI Signal Hygiene & Zero-Risk Redundancy Removal
- **R1 Pre-build version gate and false-alarm fixes.**
  - `release.yml` checks tag/`VERSION` consistency once in a lightweight pre-check job before launching the 6-target `build` matrix, preventing one mismatch from failing 6 build jobs.
  - `ci.yml`'s `windows-known-failures` distinguishes canceled/skipped upstream Windows jobs from real test regressions by reporting a clear non-regression "not checked (upstream canceled)" annotation while still failing the required check when reports are missing on non-docs-only runs.
  - Confirm `goldenKept` (`src/driver/golden.byn`) for `golden-history.tsv` and `laws-nightly.yml`'s `dev` commit resolution are on `main` (with 0.5.9), and triage `bench-nightly.yml`'s 2.5× memory growth against its stored baseline before rebaselining.
- **R2 Remove zero-risk `ci.yml` graph waste.**
  - `site` downloads and unpacks `compiler-linux-x64` instead of installing zig and rebuilding stage-0+1 from scratch.
  - Split the `other` matrix into two independent jobs (`other-linux-x64` needing `compiler-linux-x64` only, and `other-osx-arm64` needing `compiler-osx-arm64` only) so Linux checks never wait on macOS.
  - Move `windows-known-failures` from `windows-latest` to `ubuntu-latest` (`python3 -I scripts/ci/known-failures.py`), freeing a Windows runner slot.
  - Split `zig-global` cache keys into `zig-global-compiler-<os>-<arch>-<zig-hash>` (for `compiler-*` host builds) and `zig-global-test-<os>-<arch>-<zig-hash>` (for test jobs that cross-compile CRT/libc), eliminating cross-job cache thrashing.
- **R3 Docs-only PR short-circuit (Plan 024 step 4).**
  - Add a lightweight `changes` job (`scripts/ci/changes.sh`, shell exception because it runs before any compiler exists) on `pull_request` that emits `docs_only=true` only when every changed path is under `docs/` or is `README.md` or `CHANGELOG.md`.
  - When `docs_only == 'true'`, skip `compiler-*`, `golden-*`, `slow-*`, `filc-linux-x64`, and `site` while still running docs/freeze/source checks and `range-checks`; `windows-known-failures` treats `skipped` as passing only when `docs_only == 'true'`. Non-`pull_request` events (`workflow_dispatch`, and any scheduled run) never skip.
- **R4 Pre-cut release parity in `scripts/release/preflight.sh`.**
  - Add LeakSanitizer ratchet (`scripts/hardening/sanitize.sh --lsan`), Fil-C memory-safety gate (`scripts/hardening/filc.sh`), and a local frozen-file re-export check (`scripts/ci/freeze-check.sh` plus the re-export prerequisites checked by `ddc.yml`) to `scripts/release/preflight.sh` (selectable via `--step` or run in the default preflight list on Linux hosts) so failures surface before tagging.
- **R5 Separate suite failures from tracking failures in `result-cache-nightly.yml`.**
  - Report normal suite test failures (`scripts/test.sh` exit status in `record`) in a distinct status/alert bucket from `strace` file-tracking (`UNDECLARED:`) and shadow (`SOUNDNESS:`) failures, so nightly `dev` regressions are visible even when a tracking rule needs a `bar` row.

### Phase 1b — Release-Pipeline CI Deduplication
Collapses the current 5-run release redundancy (~173 GitHub Actions jobs, 54 macOS jobs, plus ~63 min on `bt01`) into 1 authoritative verification pass (`release/X.Y.Z` → `main` PR) + 1 lean tag-packaging pass (~18 macOS jobs, ~70% CI reduction):
- **R23 Drop redundant `ci.yml` push-to-`main` trigger.**
  - Remove `push: branches: [main]` from `.github/workflows/ci.yml`: `main` is PR-only, and the `release/X.Y.Z` → `main` PR already passes `ci.yml` on the exact merged tree before merge.
  - Keep `pull_request` and `workflow_dispatch` triggers (plus any scheduled run added under OD1), eliminating the duplicate 47-job / 15-macOS run triggered on every `ship.sh merge-release`.
- **R24 Extend tree-hash gate reuse to all `release.yml` verification jobs on tag push.**
  - On `push: tags: ['v*']`, replace `laws`-only reuse (`laws-reuse`) with full dry-run gate reuse (`gates-reuse`), verifying that a green `release.yml` `pull_request` or `workflow_dispatch` dry run succeeded for the exact `HEAD^{tree}` (matching `ship.sh tag`'s tree-hash invariant, with every verification job having executed under `BAYAN_RESULT_CACHE=off`).
  - Gate `memory-gate`, `leak-check`, `filc`, `editor-gate`, `ddc`, and `laws` with `if: github.event_name != 'push'` so none of them re-run on tag push; a `v*` tag push runs only `version-check`, `gates-reuse`, `build` (6 targets), `docs`, and `release`.
  - Fail closed in `gates-reuse` if `HEAD^{tree}` has no matching green `release.yml` dry run (for example, if `main` moved or a tag was pushed without a green dry run).
- **R25 Single-gate release cut flow (`scripts/release/ship.sh`).**
  - `ship.sh cut <X.Y.Z>` cuts `release/<X.Y.Z>` directly off `dev` without re-requiring a separate `dev` `gates` dispatch or running mandatory `scripts/release/preflight.sh --host bt01`.
  - Keep both checks as explicit opt-in flags on `ship.sh cut`: `--require-dev-gates` (requires green `release.yml` dry run + `ci.yml` on `dev`, including `local-ci` shard acceptance) and `--preflight` (runs `scripts/release/preflight.sh --host "${PREFLIGHT_HOSTS:-bt01}"`). Retain `ship.sh gates` and `scripts/release/preflight.sh` (with R4's expanded checks) for on-demand use.
  - Keep local cut checks mandatory inside `ship.sh cut`: `scripts/release/cut.sh --check`, `scripts/dev.sh regen-bootstrap`, `scripts/docs/check.sh`, and `scripts/ci/bootstrap-check.sh`.
  - Make the `release/X.Y.Z` → `main` PR (`ship.sh dry-run <X.Y.Z>`) the single authoritative `ci.yml` + `release.yml` gate before `ship.sh merge-release` and `ship.sh tag`.

### Phase 2 — Release & Nightly Toolchain/Stage-1 Caching + Parallel `laws`
- **R6 Toolchain caching across release and nightly workflows.**
  - Add `actions/cache@v5` for the pinned zig binary (`zig-<os>-<arch>-<hash(.zig-version, install-zig.sh)>`) and `zig-global` (`zig-global-<role>-<os>-<arch>-<hash(.zig-version)>`) across `release.yml`, `laws-nightly.yml`, `ddc.yml`, `editor-gate.yml`, `result-cache-nightly.yml`, and `bench-nightly.yml`.
  - Add `actions/cache@v5` for the pinned `.NET` SDK (`scripts/ci/install-dotnet.sh` + `global.json`) and `~/.nuget/packages` in `ddc.yml`, and for npm (`~/.npm`, keyed on `editors/vscode/package-lock.json`) in `editor-gate.yml`.
- **R7 Shared stage-1 compiler artifact per OS in `release.yml` and `result-cache-nightly.yml`.**
  - In `release.yml`, add `stage1-linux-x64` (`ubuntu-24.04`) and `stage1-macos-arm64` (`macos-15`) jobs (with `actions/cache@v5` keyed on `bootstrap/**`, `src/**`, `lib/**`, `runtime/**`, `.zig-version`, `scripts/bootstrap-build.sh`, `scripts/ci/install-zig.sh`, and runner image version, matching `ci.yml`).
  - Reuse the exact-commit stage-1 tar artifact via `BAYAN_EXE` in `build` (for `linux-x64` and `osx-arm64`), `memory-gate` (both OSes), `leak-check`, `filc`, `editor-gate`, and `laws` (when called from `release.yml`), cutting 6–8 redundant stage-0+1 builds down to 1 per shared OS. All other 4 targets (`linux-arm64`, `osx-x64`, `win-x64`, `win-arm64`) still build natively with cached zig.
  - In `result-cache-nightly.yml`, add a single `compiler` job (`ubuntu-latest`) that builds stage-1 once and uploads it as an artifact consumed by all 4 `verify-golden`, 1 `verify-others`, and 5 `record` jobs (cutting 10 builds to 1). Verify `BAYAN_EXE` remains in the Spec 020 R2 key and R27 `strace` declared inputs.
- **R8 Parallelize `laws-nightly.yml` (`laws / laws`).**
  - Split the single 93-minute `laws` job into:
    1. `nightly-modes`: runs `scripts/ci/nightly-modes.sh --jobs 4` (coverage, mutate, ownership, libc).
    2. `laws-shard` (matrix of 3–4 shards on `ubuntu-latest`): runs `scripts/selfhost/pre-push-laws.sh --shard i/N` (or an explicit time-balanced law assignment) over all enacted laws outside `BAYAN_LAWS_LEFT`.
    3. `laws-green`: depends on `[nightly-modes, laws-shard]` (no `if: always()`); uploads `laws-green-<tree>` only when every shard and `nightly-modes` succeed, preserving `laws-reuse` semantics and Spec 020 R13.
  - Extend `scripts/selfhost/pre-push-laws.sh` with `--shard i/N` (and `--list` / deterministic partition verification so the union of shards equals every enacted law once, with no duplicates and no drops).

### Phase 3 — CI Sharding & macOS Queue Relief
- **R9 Unified shard membership and time-balanced sharding (Plan 024 step 2).**
  - Unify `goldenShardCases` and `goldenListed`'s inline split in `src/driver/golden.byn` onto one function `goldenShardOf(group, caseIndex) -> shard`.
  - Implement `tools/ci/plan-shards.byn` (longest-processing-time bin packing over recorded `BAYAN_TEST_TIMINGS`, untimed groups hashed and weighed at median, groups > 500 cases split by case, union-equals-listing property tested).
  - Support `BAYAN_TEST_SHARD_MAP=<file>` in `src/driver/golden.byn` with strict validation (header shard count match, bounds `1..n`, no duplicate groups, CR LF stripping, fail-closed on unreadable set path, hash fallback for new unnamed groups).
  - Add `scripts/selfhost/result-cache.tsv` rows: `BAYAN_TEST_SHARD_MAP` as a content-hashed file input and `BAYAN_TEST_TIMINGS` as delivered-not-hashed.
  - Add per-OS `timings-<rid>` join jobs on `pull_request` into `main` / `workflow_dispatch` runs in `ci.yml` (adjusted for R23 removing `push` to `main`) saving `golden-timings-<rid>-<run_id>-<attempt>`, and run `plan-shards.byn` inside `compiler-<rid>` so every shard of one run consumes one frozen map.
- **R10 Shard count reduction and macOS 1-wave fit (Plan 024 step 3).**
  - Once balanced timings are live, reduce CI golden shard counts while honoring Spec 019 R17 (<= 45 min hard cap per job) and falling back to 12 shards if no timing map cache is present:
    - `golden-linux-x64`: 12 → 6 shards.
    - `golden-win-x64`: 12 → 6 shards (enabled by the 2026-12-21 Windows process pool, verified against R17; keep 8 if any shard exceeds 35 min). Update `windows-known-failures` to read the active shard count dynamically from `compiler-win-x64` output.
    - `golden-osx-arm64`: 12 → 4 shards so 4 golden shards + `other-osx-arm64` = 5 concurrent macOS jobs, fitting GitHub Free's 5-macOS-slot cap in one wave.
- **R11 Optional macOS PR subset and self-hosted runner tracks (gated on Owner Decisions OD1 and OD2).**
  - Subject to **OD1**, narrow PR `golden-osx-arm64` to OS-sensitive kinds (`run/`, `cli/`, `emit/`) while retaining full macOS goldens on `pull_request` into `main`, `workflow_dispatch`, and a scheduled weekly run.
  - Subject to **OD2**, execute Plan 029 (`wp1` Linux WSL and `wlt1` Windows self-hosted ephemeral runners) behind `BAYAN_RUNNERS` (`hosted` | `self`), enforcing the fork-PR guard (`github.event_name != 'pull_request' || github.event.pull_request.head.repo.full_name == github.repository`) and a script test verifying every `self-hosted` job carries it.

### Phase 4 — Local & Worktree Build Speed
- **R12 `--split-c` Phase 2: parallel compile, content-hashed globals, cache bounds.**
  - Parallelize missed `.c` unit compilations in `t9CompileSplit` (`src/driver/cache.byn`), bounded by `BAYAN_JOBS` / `min(cpuCount, 8)` with deterministic error collection and existing vanishing-object retry (`t9Attempts`).
  - Eliminate cross-module cache busting in split mode (`src/emitter/cprint/`): emit content-named literals (`byn_sym_<hash>`), path-hashed file symbols (`byn_file_<hash>`), and symbolic error constants (`BYN_ERR_<module>__<variant>`). Add an acceptance test over `src/`: editing one function body in `lexer` leaves every other `m-*.c` byte-identical.
  - Include `objects/` in `bayan cache stats` and `bayan cache clean`, and add a `bound:` test in `src/driver/bounds.byn` covering `objects/` entry and byte eviction under `$BAYAN_CACHE_MAX_MB` (`docs/memory-leaks.md` rule 3).
  - Benchmark split-built compiler runtime speed vs whole-TU compiler before considering `--split-c` as a default for dev builds (Owner Decision OD4).
- **R13 Unified cross-worktree `stage1-cache.sh`.**
  - Store stage-1 cache entries under `$(git rev-parse --git-common-dir)/../.cache/stage1` (mirroring `scripts/pinned-bayan.sh`, with `CACHEDIR.TAG` and bounded LRU eviction, default 6 entries across worktrees) instead of per-worktree `tmp/stage1-cache`.
  - Unify the cache key contract across `scripts/dev.sh`, `scripts/bootstrap-build.sh`, and `scripts/test.sh` via one helper function in `scripts/stage1-cache.sh` (`cc` identity, stage-0 optimization flag, `zig` version, `uname -sm`, and tree hashes of `src`, `bootstrap`, `lib`, `runtime`) so a stage-1 built by any script or worktree hits in all others.
- **R14 Stage-0 optimization level (`-O0` vs `-O1`).**
  - Benchmark stage-0 compile + stage-1 self-build total wall time across `zig cc` (`-O0` vs `-O1`) and host `cc` (gcc/clang `-O0` vs `-O1`) on Linux and macOS.
  - Switch `scripts/bootstrap-build.sh` (and `scripts/pinned-bayan.sh` if net faster) to `-O0` for `zig cc` (where `-O1` took 354 s vs 62 s at `-O0`) if total stage-0 + stage-1 wall time drops cleanly; include the stage-0 flag in the unified `stage1-cache.sh` key.
- **R15 Driver pre-front-end cache completions (Decision 026 items 6 & 8; Plan 026).**
  - **Decision 026 item 6:** Share a bounded `BAYAN_CACHE` across `evals/llm` task builds (`scripts/ci/llm-eval-smoke.sh` and the eval runner) instead of rebuilding runtime/programs per task.
  - **Decision 026 item 8:** Remove the absolute checkout root path from `projectKey` (`src/driver/cache.byn`) and key `--package` builds by normalized relative paths so two worktrees on identical source share program and project cache hits (preserve `#line` / debug-path correctness via `-ffile-prefix-map` or relative paths).
  - **Plan 026 double tree hash:** Replace the second full disk walk in `t5ProjectHolds` (`src/driver/build.byn`) with single-pass hashing from the front end's `SourceText` buffers (plus directory listings for non-source entries), verifying no file changed without reading every `.byn` file twice.

### Phase 5 — Remote Host & Pre-Push Speed (`wp1` / `wlt1` / `bt01`)
- **R16 Incremental git transfer in `scripts/hosts/run.sh`.**
  - Before creating a bundle, query the remote clone's existing refs (or cached base commit) in one lightweight SSH probe and create an incremental `git bundle create <file> ^<remote-base> <runref> dev` when `<remote-base>` is an ancestor in the local repo, falling back automatically to a full bundle for a fresh clone or diverged base.
  - Skip the unconditional remote `git fetch https://github.com/ikhbat-org/bayan ...` in `in-clone.sh`'s `prepush` step when `run.sh` already bundled current `origin/dev` and `origin/main` refs (verified by commit SHA), falling back to network fetch only when a ref is missing or stale.
- **R17 LRU cache trimming in `scripts/hosts/in-clone.sh`.**
  - Replace the cliff-edge `rm -rf "$zcache"` (at > 4 GB) and `rm -rf "$d/tmp/zig-local"` (at > 8 GB) with an LRU trim down to a target watermark (e.g., trim oldest entries to 75% of cap, preserving hot CRT/libc artifacts), keeping the same hard ceiling and crash-safe locking.
- **R18 Shared `pinned-bayan.sh` across host clones.**
  - Allow `scripts/pinned-bayan.sh` to honor a host-shared cache root (`BAYAN_PINNED_CACHE`, set by `in-clone.sh` to `~/code/.hosts/pinned-bayan`) so multiple clones (`warm`, `preflight`, feature clones) on `wp1`, `wlt1`, and `bayan-test01` reuse one pinned compiler per bootstrap seed instead of rebuilding per clone.

### Phase 6 — Golden Front-End & Cache Architecture
- **R19 Isolate `BAYAN_VERIFY_OWNERSHIP=1` cost.**
  - Benchmark `golden` (`run/`, `emit-c/`, `diag/`, `emit/`) on `wlt1` idle with `BAYAN_VERIFY_OWNERSHIP=1` vs `0` using `BAYAN_TEST_TIMINGS` to determine whether the ownership verifier consumed the 2026-12-19 compile-once gain, and profile any quadratic hotspot found.
- **R20 Shared front-end pass per unique input across `emit-c`.**
  - Where multiple `emit-c` cases compile the same source input (or differ only in post-check lowering/options), cache or share the parsed/type-checked IR per unique `(input-hash, target, mode)` inside a worker batch without exceeding the 15 MB worker RSS bound (`docs/memory-leaks.md` rule 8). Gate landing on a measured >= 20% reduction in `emit-c` wall time with byte-identical golden output.
- **R21 Extend local `goldencache.byn` to exported kinds.**
  - Extend `src/driver/goldencache.byn` to cover exported cases (`goldenExported`) by including the hashes of `tests/cases/EXPORT.tsv`, `tests/cases/programs/`, and the case's resolved `input.tsv` targets in the case key, raising or sizing the bucket cap only as bounded by `docs/memory-leaks.md` rule 3.
  - Strictly preserve `goldenCacheWanted` bypass: disabled whenever `CI`, `BAYAN_RESULT_CACHE=off`, `BAYAN_GOLDEN_CACHE=off`, `BAYAN_UPDATE`, `--no-cache`, `--coverage`, or `--mutate` is set (Spec 020 R13).
- **R22 Whole-compiler `emit-c` optimization option (gated on Owner Decision OD3).**
  - Subject to **OD3**, build the 14 whole-compiler `emit-c` cases (currently 156–202 s and 1.3–2.5 GB RAM each at `-O2`) with `-O0` or `--split-c`, cutting cold C compile time by ~1,600 CPU-s and peak RAM by ~50% so `bayan-test01` can run at `--jobs 8` without OOM.

## Open Owner Decisions
Implementations blocked on an owner call must pause at that gate and present measured data; non-gated phases proceed in order.

| ID | Phase | Decision needed | Default if deferred |
|---|---|---|---|
| **OD1** | Phase 3 | Narrow PR `golden-osx-arm64` to OS-sensitive kinds (`run/`, `cli/`, `emit/`), keeping full macOS goldens on `main`, `workflow_dispatch`, and weekly schedule? | Keep full macOS goldens on PRs (still cut 12 → 4 shards). |
| **OD2** | Phase 3 | Approve Plan 029 self-hosted runners on `wp1` (WSL) and `wlt1` (Windows) under the public-repo fork-PR guard and dedicated ephemeral accounts? (Note: neither host runs macOS.) | Stay 100% GitHub-hosted. |
| **OD3** | Phase 6 | Allow the 14 whole-compiler `emit-c` cases to compile their C at `-O0` (saving ~1,600 CPU-s and ~50% RAM; `-O2` remains tested by release stage-2 and CI stage-1), or require `--split-c` at `-O2` instead? | Keep `-O2`; test `--split-c` first. |
| **OD4** | Phase 4 | Enable `--split-c` as the default for local `debug`/`safe` `bayan build` once Phase 2 lands and split-built compiler runtime speed is measured? | Keep `--split-c` / `BAYAN_SPLIT_C=1` opt-in. |
| **OD5** | Phase 1 | Accept the 2.5× compiler-build allocation growth in `bench-nightly.yml` and dispatch `rebaseline=true`, or hold `bench-nightly` red until an allocation fix lands? | Keep `bench-nightly` red and file a tracked fix task. |

## Success Metrics & Target Budgets

| Metric / Workflow | Current Baseline (Dec 2026 / `0.5.9-rc`) | Target After Spec 039 | Primary Phases |
|---|---|---|---|
| Full release pipeline CI volume | ~173 GH Actions jobs (54 macOS) + ~63 min `bt01` (5 passes) | 1 PR verification pass + lean tag pass (~18 macOS jobs, ~70% CI reduction) | Phase 1b |
| `release.yml` tag push (`vX.Y.Z`) jobs | 16 jobs (all verification except `laws` re-run) | `version-check`, `gates-reuse`, 6 `build` targets, `docs`, `release` (0 verification re-runs) | Phase 1b, Phase 2 |
| `release.yml` wall clock (dry run) | ~93 min (`laws / laws` 5,608 s) | <= 35 min | Phase 1, Phase 2 |
| `release.yml` stage-0+1 builds per run | 6–8 redundant builds (Linux + macOS) | 1 per shared OS (2 total for x64 Linux + arm64 macOS) | Phase 2 |
| `laws / laws` wall clock | 5,608 s (~93 min) | <= 28–32 min (parallel `nightly-modes` + 3–4 shards) | Phase 2 |
| `result-cache-nightly.yml` compiler builds | 10 uncached builds / night | 1 build / night (shared artifact) | Phase 2 |
| `ci.yml` first-attempt green wall clock | 74–86 min (often 110–524 min w/ retries) | <= 35–45 min | Phase 1, Phase 3 |
| `ci.yml` macOS golden waves (5-slot cap) | 3 waves (14–15 jobs; 29 min median queue) | 1 wave (5 jobs: 4 shards + `other-osx-arm64`) | Phase 3 |
| `ci.yml` golden shard skew (max / min) | ~1.9× Linux, ~1.6× Windows | <= 1.25× per OS | Phase 3 |
| `ci.yml` docs-only PR wall clock | ~75 min (runs full matrix) | <= 10 min | Phase 1 |
| `wp1` remote `pre-push` wall clock | 441 s (7.4 min) | <= 240 s (~4 min) | Phase 5 |
| Local `src/` edit rebuild (1 file in `lexer`) | ~77 s whole TU / 13 s serial `--split-c` | <= 6–8 s parallel `--split-c` | Phase 4 |
| Cross-worktree clean stage-1 lookup | Full rebuild (~115 s) on key mismatch | <= 2 s shared `<git-common-dir>` hit | Phase 4 |
| Cold stage-0 compile on `zig cc` | ~354 s (`-O1`) | <= 75 s (`-O0`, if net faster w/ stage-1) | Phase 4 |
| `emit-c` golden front-end share | 80% of cold golden case time | >= 20% reduction in `emit-c` wall time | Phase 6 |

## Acceptance Criteria
- **Phase 1:** A docs-only PR skips compiler and golden jobs and finishes green in <= 10 min; a 1-line `src/` edit runs the full matrix; `site` downloads `compiler-linux-x64`; `other-linux-x64` starts without waiting for `compiler-osx-arm64`; `windows-known-failures` runs on `ubuntu-latest`; `preflight.sh --dry-run` lists LSan, Fil-C, and frozen-reexport steps; `result-cache-nightly` distinguishes suite failures from `UNDECLARED:`/`SOUNDNESS:` failures.
- **Phase 1b:** `.github/workflows/ci.yml` has no `push: branches: [main]` trigger and merging a release PR starts zero duplicate `ci.yml` runs; a `v*` tag push runs only `version-check`, `gates-reuse`, `build` (6 targets), `docs`, and `release` and fails closed when `HEAD^{tree}` has no matching green dry run; `ship.sh cut <X.Y.Z>` runs `cut.sh --check`, `regen-bootstrap`, `docs/check.sh`, and `bootstrap-check.sh` without requiring `dev` `gates` or `bt01` preflight unless `--require-dev-gates` or `--preflight` is passed; `scripts/release/release-workflow.test.sh` and `scripts/release/ship.test.sh` pass.
- **Phase 2:** A `release.yml` dry run completes in <= 35 min with `laws-green-<tree>` uploaded only after `nightly-modes` and all law shards pass; every enacted law runs exactly once (proven by shard-union test); `BAYAN_RESULT_CACHE=off` remains enforced across all release and law jobs (Spec 020 R13 tests pass); `result-cache-nightly` runs 1 compiler build instead of 10.
- **Phase 3:** `tools/ci/plan-shards.byn` tests prove union-equals-listing and LPT balance; `goldenShardCases` and `goldenListed` agree on every case; a live `ci.yml` run uses `BAYAN_TEST_SHARD_MAP` with shard spread <= 1.25× and <= 5 concurrent macOS jobs; missing timing cache falls back cleanly to 12 shards.
- **Phase 4:** Editing one body in `src/lexer` recompiles 1 unit under `--split-c` with every other `m-*.c` byte-identical; parallel `t9CompileSplit` beats serial cold compile by >= 2× on multi-core hosts; `bayan cache stats`/`clean` and `bounds.byn` cover `objects/`; `dev.sh`, `bootstrap-build.sh`, and `test.sh` share stage-1 hits across worktrees; `projectKey` hits across two worktrees at different paths; `t5ProjectHolds` performs one disk read per source file.
- **Phase 5:** `run.sh` sends an incremental bundle (< 1 MB for small branches) to a warm host clone and falls back to a full bundle on a fresh clone; `in-clone.sh` trims `zig-cache` via LRU without wiping hot entries; `pinned-bayan.sh` hits across distinct clones on one host.
- **Phase 6:** Measured breakdown isolates `BAYAN_VERIFY_OWNERSHIP=1` cost; shared `emit-c` front-end pass stays under the 15 MB worker RSS bound and produces byte-identical golden output; local `goldencache.byn` caches exported kinds locally and stays strictly disabled under `CI` and `BAYAN_RESULT_CACHE=off`.

## Verification & Rollback
Every phase lands independently and is measured before the next phase starts:
- **Phase 1–2 (Workflows & scripts):** Validate every workflow and release-script change with `scripts/ci/script-tests.sh` (`script-tests.test.sh`, `result-cache-nightly*.test.sh`, `preflight.test.sh`, `release-workflow.test.sh`, `ship.test.sh`) and a dispatched run on a work branch before merging. Rollback is a single revert commit per workflow/script with zero persistent state impact (restoring `push: branches: [main]`, per-job tag runs, or `ship.sh cut` defaults if needed).
- **Phase 3 (Sharding):** Run `plan-shards.byn` and `golden.byn` tests locally (`wp1`/`wlt1`), verify shard union equals the unsharded golden run on `wp1`, then dispatch `ci.yml`. Rollback: unset `BAYAN_TEST_SHARD_MAP` or revert shard counts to 12 in `ci.yml`.
- **Phase 4 (Compiler/driver caches):** Run targeted driver tests (`src/driver/cache*.test.byn`, `src/driver/bounds.byn`), `scripts/bootstrap-build-cache.test.sh`, `scripts/test-need-driver.test.sh`, and full suite on `wp1`/`wlt1`; regenerate `bootstrap/` in the same branch when `src/` changes. Rollback: bump cache schema version / disable `--split-c` default / revert `-O0` flag in `bootstrap-build.sh`.
- **Phase 5 (Host tools):** Extend `scripts/hosts/hosts.test.sh` (offline stub-SSH tests for incremental bundle, fallback, LRU trim, shared pin) and verify on `wp1` and `bayan-test01`. Rollback: revert `run.sh` / `in-clone.sh` / `pinned-bayan.sh` (warm clones remain valid).
- **Phase 6 (Golden runner & local cache):** Run full golden parity comparison on `wlt1` (with and without shared pass / cache) plus the 15 MB worker memory bound (`scripts/release/memory-gate.sh` on Linux). Rollback: feature flag / schema bump in `goldencache.byn` or revert `golden.byn`.

## Law Candidates
- **Shard partition completeness:** For every `N >= 1` and every valid timing map, the union of `goldenShardOf` over `1..N` equals the full case listing with zero duplicates and zero drops; the same holds for `pre-push-laws.sh --shard i/N` over all enacted laws outside `BAYAN_LAWS_LEFT`.
- **R13 gate immunity:** No workflow change in `release.yml`, `laws-nightly.yml`, `ddc.yml`, `editor-gate.yml`, or `preflight.sh` enables `BAYAN_RESULT_CACHE=on` or `BAYAN_GOLDEN_CACHE=on`.
- **Exact-tree tag gate integrity:** A `v*` tag push in `release.yml` skips verification jobs only when `gates-reuse` confirms a green `release.yml` dry run (`pull_request` or `workflow_dispatch`, executed with `BAYAN_RESULT_CACHE=off`) matching `HEAD^{tree}` exactly; any tree mismatch fails closed before `release`.
- **Split-C determinism:** Changing one function body in one module under `--split-c` leaves every other module's emitted `.c` unit byte-identical and produces an executable whose output matches a whole-TU build.
