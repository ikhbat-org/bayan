# 039 — Plan
Spec: ./039-spec.md
Status: draft
Release: unscheduled
Sources: `./039-spec.md`; `docs/audits/2026-12-27-release-time-and-ci-failures.md`; `docs/plans/2026-12-03-024-ci-speedups.md`; `docs/plans/2026-12-03-026-build-cache-key.md`; `docs/plans/2026-12-05-029-self-hosted-runners.md`; `docs/design/2026-12-19-per-module-c-cache.md`; `docs/design/2026-12-19-test-time-budget.md`

## Approach
Deliver the speedups in independent, measured phases ordered by risk-to-payoff ratio:

1. **Phase 1 — CI signal hygiene & zero-risk redundancy removal.** No compiler or runtime changes; pure workflow and shell-script fixes that eliminate false alarms, unblock Linux from macOS, stop rebuilding stage-1 in `site`, move `windows-known-failures` to Linux, add docs-only skipping, expand `preflight.sh`, and split `result-cache-nightly.yml` failure signals.
2. **Phase 1b — Release-pipeline CI deduplication.** Collapse the 5-run release redundancy (~173 GitHub Actions jobs, 54 macOS jobs, plus ~63 min `bt01`) into 1 authoritative verification pass (`release/X.Y.Z` → `main` PR) + 1 lean tag-packaging pass (~18 macOS jobs, ~70% CI reduction): remove `push: branches: [main]` from `ci.yml` (R23), extend tree-hash gate reuse (`gates-reuse`) to all `release.yml` verification jobs on `v*` tag push (R24), and make `ship.sh cut` cut directly off `dev` with `--require-dev-gates` and `--preflight` as opt-in flags (R25).
3. **Phase 2 — Release & nightly toolchain/stage-1 caching + parallel `laws`.** Introduce `actions/cache@v5` for toolchains across every release/nightly workflow, share one exact-commit stage-1 binary per OS across `release.yml` (and one across `result-cache-nightly.yml`), and split `laws / laws` into parallel `nightly-modes` + 3–4 enacted-law shards behind a strict join job for `laws-green-<tree>`.
4. **Phase 3 — CI sharding & macOS queue relief.** Complete Plan 024 steps 2–3: unify shard membership in `src/driver/golden.byn`, build `tools/ci/plan-shards.byn`, save timings, plan one frozen map per OS in `compiler-<rid>`, and reduce shard counts (Linux 12 → 6, Windows 12 → 6, macOS 12 → 4) to fit GitHub Free's 5-macOS cap in one wave. Gate macOS PR subsetting (OD1) and Plan 029 self-hosted runners (OD2) on owner decisions.
5. **Phase 4 — Local & worktree build speed.** Complete `--split-c` Phase 2 (parallel unit compiles in `t9CompileSplit`, content-named globals in `cprint/`, `bayan cache stats`/`clean` and `bounds.byn` coverage), unify `scripts/stage1-cache.sh` under `<git-common-dir>`, benchmark and tune stage-0 `-O0` for `zig cc`, share `BAYAN_CACHE` in `evals/llm`, remove checkout path from `projectKey`, and eliminate the double `t9TreeHash` in `t5ProjectHolds`.
6. **Phase 5 — Remote host & pre-push speed.** Upgrade `scripts/hosts/run.sh` to incremental `git bundle` transfers against remote clone tips, switch `scripts/hosts/in-clone.sh` from cliff-edge `rm -rf` cache wipes to LRU trimming, share `pinned-bayan.sh` across host clones via `BAYAN_PINNED_CACHE`, and avoid redundant `origin` fetches during `prepush`.
7. **Phase 6 — Golden front-end & cache architecture.** Isolate `BAYAN_VERIFY_OWNERSHIP=1` cost first; build a memory-bounded shared front-end pass for `emit-c` only if measurements justify it; extend local `src/driver/goldencache.byn` to exported kinds while preserving strict CI/R13 bypass; resolve OD3 on the 14 whole-compiler `emit-c` cases.

Each phase lands on its own branch off `dev`, records before/after timings from a real run, and never mixes compiler changes with unrelated workflow edits.

## Phase-by-Phase Technical Design

### Phase 1 — CI Signal Hygiene & Zero-Risk Redundancy Removal
- **`release.yml` version pre-check:** Add a fast `version-check` job (`ubuntu-24.04`, 5 min timeout) running `scripts/release/package.sh check-tag` / `check-dry-run-tag` and `scripts/docs/check.sh`. Make `build` (and downstream jobs) `needs: version-check`, removing duplicate tag checks from the 6 matrix entries.
- **`ci.yml` graph cleanup:**
  - Add `changes` job (`ubuntu-latest`, 5 min timeout) running `scripts/ci/changes.sh` on `pull_request` (depth-1/treeless diff over `base..head`; `docs_only=true` iff all paths match `docs/**`, `README.md`, or `CHANGELOG.md`; always `false` on `push`/`workflow_dispatch`).
  - Split `other` into `other-linux-x64` (`needs: [changes, compiler-linux-x64]`, running docs/freeze/scans always and full `--skip golden` when `!docs_only`) and `other-osx-arm64` (`needs: [changes, compiler-osx-arm64]`, skipped on `docs_only`).
  - Update `site` to `needs: [changes, compiler-linux-x64]`, download `compiler-linux-x64`, and run `BAYAN="$BAYAN_EXE" sh site/build.sh` (dropping its zig install and `bootstrap-build.sh`).
  - Move `windows-known-failures` to `runs-on: ubuntu-latest`, invoke `python3 -I scripts/ci/known-failures.py`, exit 0 when `docs_only == 'true'` and Windows jobs were skipped, and emit a distinct `::notice::` / stderr line when upstream Windows jobs were canceled (still exiting 1 on missing reports for code runs).
  - Change `zig-global` cache keys in `ci.yml` from `zig-global-<os>-<arch>-<hash>` to `zig-global-compiler-<os>-<arch>-<hash>` (in `compiler-*`) and `zig-global-test-<os>-<arch>-<hash>` (in `golden-*`, `other-*`, `slow-*`).
- **`scripts/release/preflight.sh`:** Add `lsan` (`scripts/hardening/sanitize.sh --lsan`), `filc` (`scripts/hardening/filc.sh`, using cached Fil-C from `scripts/hardening/install-filc.sh`), and `freeze-reexport` (`scripts/ci/freeze-check.sh HEAD` plus re-export metadata verification) as preflight steps on Linux hosts (`local`, `bt01`, `wsl`), plus `--only <step>` for targeted re-runs. Update `scripts/release/preflight.test.sh`.
- **`result-cache-nightly.yml`:** Emit separate summary outputs and alert sections for `suite` failures (from `scripts/test.sh` non-zero exit in `record`) vs `tracking` failures (`UNDECLARED:` in `verify-*` or `SOUNDNESS:` in `shadow`), updating `scripts/ci/nightly-alert.sh` and `scripts/ci/result-cache-nightly*.test.sh`.

### Phase 1b — Release-Pipeline CI Deduplication
- **Drop redundant `ci.yml` push-to-`main` trigger (R23):**
  - Remove `push: branches: [main]` from `.github/workflows/ci.yml`, keeping `pull_request` and `workflow_dispatch` (since `main` is PR-only and the `release/X.Y.Z` → `main` PR already validates the exact tree before merge).
  - Update `ci.yml` header comments, `changes` non-`pull_request` guard, and any trigger checks in `scripts/ci/script-tests.test.sh`.
- **Full tree-hash gate reuse in `release.yml` (R24):**
  - Replace `laws-reuse` (`scripts/ci/laws-green-for-tree.sh`) with `gates-reuse` (`scripts/ci/release-gates-for-tree.sh`, `if: github.event_name == 'push'`, `needs: version-check`, `permissions: { actions: read, contents: read }`).
  - On dry runs (`pull_request` into `main` and `workflow_dispatch`), add a lightweight `gates-green` join job (`if: github.event_name != 'push'`, `needs: [version-check, memory-gate, leak-check, filc, editor-gate, ddc, laws]`, running on success only) that writes and uploads `release-gates-green-<tree>` for `HEAD^{tree}`, while `scripts/ci/release-gates-for-tree.sh` verifies both a matching green `release.yml` `pull_request`/`workflow_dispatch` run for `HEAD^{tree}` (matching `ship.sh tag`'s invariant) and/or its non-expired `release-gates-green-<tree>` record, failing closed on any mismatch.
  - Guard all 6 verification jobs (`memory-gate`, `leak-check`, `filc`, `editor-gate`, `ddc`, `laws`) with `if: github.event_name != 'push'` so tag push (`push: tags: ['v*']`) runs only `version-check`, `gates-reuse`, `build` (6 targets), `docs`, and `release`.
  - Update `release` job `needs` and `if:` condition so tag pushes require `version-check`, `gates-reuse`, `build`, and `docs` to succeed (never starting on `pull_request` or `dry_run: true`), and update `scripts/release/release-workflow.test.sh` to enforce both dry-run and tag-push invariants.
- **Single-gate `ship.sh cut` flow (R25):**
  - Update `scripts/release/ship.sh` `cut <X.Y.Z> [--require-dev-gates] [--preflight]` to cut `release/<X.Y.Z>` directly off `dev` by default without checking `dev` `gates` runs or running `preflight.sh --host bt01`.
  - Keep `require_clean`, `verify-dev`, `scripts/release/cut.sh --check`, `scripts/release/cut.sh`, `scripts/dev.sh regen-bootstrap`, `scripts/docs/check.sh`, `scripts/ci/bootstrap-check.sh`, and 3-commit `split_commits` mandatory on every cut.
  - Gate the prior `dev` `release.yml` + `ci.yml` check (including `local-ci` shard acceptance) behind `--require-dev-gates`, and gate `scripts/release/preflight.sh --host "${PREFLIGHT_HOSTS:-bt01}"` behind `--preflight`. Keep `ship.sh gates` and `scripts/release/preflight.sh` (with R4's added steps) intact for on-demand runs.
  - Update `scripts/release/ship.test.sh` (covering default cut, `--require-dev-gates`, `--preflight`, and mandatory local check failures) and `docs/RELEASING.md`.

### Phase 2 — Release & Nightly Toolchain/Stage-1 Caching + Parallel `laws`
- **Toolchain caching (`actions/cache@v5`):**
  - Zig binary: `path: ${{ runner.temp }}/zig`, `key: zig-${{ runner.os }}-${{ runner.arch }}-${{ hashFiles('.zig-version', 'scripts/ci/install-zig.sh') }}` in `release.yml`, `laws-nightly.yml`, `ddc.yml`, `result-cache-nightly.yml`, `bench-nightly.yml`. Skip download inside `install-zig.sh` when the pinned binary is already present in target dir (verify `install-zig.sh` is idempotent on cache hit).
  - Zig global cache: `path: tmp/zig-global`, keyed by role + OS + arch + `.zig-version`.
  - `ddc.yml`: cache `${{ runner.temp }}/dotnet` keyed on `scripts/ci/install-dotnet.sh` and `global.json` (plus `~/.nuget/packages` keyed on the frozen project/lock files); make `install-dotnet.sh` fast-path when `$dest/dotnet --version` matches the pinned version.
  - `editor-gate.yml`: cache `~/.npm` keyed on `editors/vscode/package-lock.json` (`actions/cache@v5`) and add zig cache if `BAYAN_EXE` is built locally.
- **Shared stage-1 artifacts:**
  - `release.yml`: add `stage1-linux-x64` (`ubuntu-24.04`) and `stage1-macos-arm64` (`macos-15`) after `version-check`. Each uses `actions/cache@v5` for `tmp/bootstrap-build/bayan-stage1*` (exact same key formula as `ci.yml`, including runner `ImageVersion`), packs `compiler.tar`, and uploads `release-stage1-<rid>` (`retention-days: 1`).
  - Downstream Linux jobs (`build` `linux-x64`, `memory-gate` `ubuntu-24.04`, `leak-check`, `filc`, `editor-gate`, `laws`) download `release-stage1-linux-x64` and pass `BAYAN_EXE`; macOS jobs (`build` `osx-arm64`, `memory-gate` `macos-15`) download `release-stage1-macos-arm64`.
  - Accept an optional `workflow_call` input `stage1_artifact` (default empty) in `editor-gate.yml` and `laws-nightly.yml`: when called from `release.yml`, they download that artifact instead of rebuilding stage-0+1; when triggered standalone (push to `dev` / schedule), they build stage-1 with the same `actions/cache@v5` cache.
  - Note on `memory-gate.sh` and `editor-gate.sh`: both already honor `$BAYAN_EXE` without rebuilding. `leak-check` and `filc` drop `scripts/release/build-driver.sh` when `BAYAN_EXE` is supplied from `release-stage1-linux-x64`.
  - `result-cache-nightly.yml`: add `compiler` job (`needs: gate`, `if: needs.gate.outputs.skip != '1'`) building stage-1 once and uploading `nightly-stage1-linux-x64`. Every `verify-golden`, `verify-others`, and `record` job downloads it, unpacks to `tmp/bootstrap-build/bayan-stage1`, and sets `BAYAN_EXE`. Verify `result-record.byn` sees `tmp/bootstrap-build/bayan-stage1` as the declared `BAYAN_EXE` input (no new `UNDECLARED:` rows).
- **Parallel `laws-nightly.yml`:**
  - Extend `scripts/selfhost/pre-push-laws.sh` with `--shard <i/N>` (and `--weights <file>` or deterministic round-robin/LPT over measured law durations) and `--list-enacted`. Add a script test verifying shard union == full enacted set with no overlap.
  - Split `laws-nightly.yml` into `nightly-modes` (runs `scripts/ci/nightly-modes.sh --jobs 4`) and `laws-shard` (matrix `shard: [1, 2, 3, 4]`, `shards: [4]`, each running `pre-push-laws.sh --shard i/4`). Both download `release-stage1-linux-x64` when called from `release.yml`, or a single `laws-compiler` job on scheduled/dispatched runs.
  - Add `laws-green` (`needs: [commit, nightly-modes, laws-shard]`, runs on success only) to write and upload `laws-green-<tree>`. `release.yml`'s `gates-reuse` (R24) remains compatible on tag push.

### Phase 3 — CI Sharding & macOS Queue Relief
- **Golden shard unification (`src/driver/golden.byn`):**
  - Extract `goldenShardOf(group, caseIndex, count, split, map) -> i64` and route both `goldenShardCases` and `goldenListed` through it. Add unit test proving identical assignment across the full `tests/cases` listing.
  - Implement strict map parser for `BAYAN_TEST_SHARD_MAP`: header `# shards=<N>`, `<group>\t<shard>` rows, CR LF strip, range check `1..N`, duplicate-group rejection, fail-closed exit 2 if `BAYAN_TEST_SHARD_MAP` is set to a missing/unreadable file, hash-slot fallback for unnamed groups, and >500-case split precedence.
  - Update `scripts/selfhost/result-cache.tsv` and `tools/selfhost/result-cache.byn` (if needed) so `BAYAN_TEST_SHARD_MAP` hashes file content and `BAYAN_TEST_TIMINGS` is delivered-not-hashed; add mutation/hit tests.
- **Shard planner (`tools/ci/plan-shards.byn`):**
  - Pure Bayān tool reading timing TSV (`BAYAN_TEST_TIMINGS`) and `bayan test --list` (or `goldenDiscover` listing), placing untimed groups by stable hash at median weight first, then LPT-packing timed groups onto least-loaded shards.
  - Test blocks cover LPT ordering, tie-breaking, median weighting of untimed groups, >500-case groups, and exact union-equals-listing.
- **`ci.yml` timing loop & shard reduction:**
  - `compiler-<rid>` restores `golden-timings-<rid>-`, runs `plan-shards.byn` when timings exist, outputs `shards` (e.g., `6` Linux, `6` Windows, `4` macOS; fallback `12` when no timing cache exists) and bundles `shard-map.tsv` inside `compiler.tar`.
  - Each `golden-<rid>` matrix reads shard count (or `fromJSON` matrix from `compiler-<rid>` outputs), sets `BAYAN_TEST_TIMINGS` on `main` pushes, and uploads timing artifacts.
  - `timings-<rid>` (`if: (github.event_name == 'pull_request' && github.base_ref == 'main') || github.event_name == 'workflow_dispatch'`, `needs: golden-<rid>`, adjusted for R23 removing `push` to `main`) merges shard timing files, prints `shard spread <rid>: slowest ...`, and saves `golden-timings-<rid>-<run_id>-<attempt>` via `actions/cache/save@v5`.
  - `windows-known-failures` reads `needs.compiler-win-x64.outputs.shards` to check reports `other` plus `1..N`.
- **Owner-gated extensions (OD1, OD2):** Implement only after explicit owner approval; Plan 029's fork guard and `BAYAN_RUNNERS` switch follow `docs/plans/2026-12-05-029-self-hosted-runners.md` verbatim.

### Phase 4 — Local & Worktree Build Speed
- **`--split-c` Phase 2 (`src/emitter/cprint/`, `src/driver/cache.byn`, `src/driver/bounds.byn`):**
  - Content-named globals in split mode: `byn_sym_<sha256-16>` for string literals (with finding 4's if/else chain for `Symbol` `switch`), `byn_file_<sha256-16>` for file tables, and `BYN_ERR_<module>__<variant>` macros in `bayan-prog.h`. Gate on an automated `src/` test verifying an edit in `lexer` changes only `m-lexer.c`.
  - Parallel unit compile in `t9CompileSplit`: collect all cache-missed units first, dispatch up to `min(cpuCount, 8)` (or `BAYAN_JOBS`) `cc -c` processes concurrently (using `Io.start` / `scope` or worker pool consistent with `src/driver/test.byn` and `docs/memory-leaks.md` rules), collect exit codes/stderr deterministically in unit order, store each `.o` atomically, then run `t9LinkIn`. Keep `t9Attempts` vanishing-object retry.
  - Add `objects/` byte and entry counts to `bayan cache stats` and deletion to `bayan cache clean`; add a `bound:` test in `src/driver/bounds.byn` exercising both the 20,000-entry and `$BAYAN_CACHE_MAX_MB` byte caps.
  - Benchmark split-built vs whole-built compiler on `wlt1` to inform OD4.
- **Unified `stage1-cache.sh`:**
  - Move cache directory from `$root/tmp/stage1-cache` to `$(git rev-parse --git-common-dir)/../.cache/stage1` (write `CACHEDIR.TAG`, keep 6 newest entries with 2-hour active grace matching `pinned-bayan.sh`).
  - Add `stage1-cache.sh identity` (or canonical key builder inside `key`) that derives the exact C compiler + stage-0 flags + zig version + `uname -sm`, and update `scripts/dev.sh`, `scripts/bootstrap-build.sh`, and `scripts/test.sh` to call it with the same key schema. Update `scripts/bootstrap-build-cache.test.sh` and `scripts/test-need-driver.test.sh`.
- **Stage-0 `-O0` benchmark & switch:**
  - Run a 3-trial A/B measurement on `wlt1` (Linux `zig cc` and `gcc`) and `mb1` (macOS `cc` clang and `zig cc`): measure stage-0 compile time + stage-1 self-build time at `-O0` vs `-O1`.
  - Apply `-O0` in `scripts/bootstrap-build.sh` for compilers where total `(stage-0 + stage-1)` time improves (expected for `zig cc`), encoding `stage0-O0` / `stage0-O1` in the `stage1-cache.sh` key.
- **Decision 026 items 6 & 8 + Plan 026 single-pass hash:**
  - `evals/llm`: export a persistent bounded `BAYAN_CACHE` (e.g., `tmp/llm-eval-cache`, reusing runtime objects and unchanged builds across tasks) in `scripts/ci/llm-eval-smoke.sh` and the eval runner.
  - Path-free `projectKey`: drop the absolute `root` argument from `projectKey` (`src/driver/cache.byn`, `src/driver/build.byn`), normalizing manifest/dependency paths relative to project root and passing `-ffile-prefix-map=<root>=.` when building cached objects so two worktrees hit the same key.
  - Single-pass `t5ProjectHolds`: compute the source-tree hash once from the front end's `SourceText` buffers (plus directory listings for non-`.byn` entries) and compare against the pre-compile stat/hash or key after compile without re-reading every `.byn` file from disk twice.

### Phase 5 — Remote Host & Pre-Push Speed
- **Incremental bundles (`scripts/hosts/run.sh`, `scripts/hosts/in-clone.sh`):**
  - Query remote clone's `HEAD` and `dev` SHAs in the existing kit-setup SSH call (zero extra round trips).
  - If the local repo has those commits (`git cat-file -e <sha>^{commit}`), build an incremental bundle `git bundle create -q "$bundle" "^$rhead" "^$rdev" "$runref" dev`; verify non-empty bundle or handle zero-object no-op cleanly; fall back to full bundle on fresh clones or missing commits.
  - For `prepush`, include `origin/dev` and `origin/main` in the bundle when local refs exist and pass `--have-origin-refs` to `in-clone.sh` so `in-clone.sh` skips the remote HTTPS `git fetch` unless a ref is missing or `--refresh-origin` is requested.
- **LRU zig cache trim (`scripts/hosts/in-clone.sh`):**
  - Replace `rm -rf "$zcache"` (> 4096 MB) and `rm -rf "$d/tmp/zig-local"` (> 8192 MB) with a helper that deletes the oldest leaf directories/files by mtime/atime until size drops below 75% of the cap (3072 MB / 6144 MB), holding an advisory `flock` on `$HOME/code/.hosts/zig-cache.lock` so concurrent clones never race during trim.
- **Shared `pinned-bayan.sh` cache:**
  - Support `BAYAN_PINNED_CACHE` override in `scripts/pinned-bayan.sh` (defaulting to `<git-common-dir>/../.cache/bayan`), and export `BAYAN_PINNED_CACHE=$HOME/code/.hosts/pinned-bayan` in `scripts/hosts/in-clone.sh`.

### Phase 6 — Golden Front-End & Cache Architecture
- **Step 6.1 — Measure `BAYAN_VERIFY_OWNERSHIP=1`:**
  - Run idle A/B timing on `wlt1` (`golden run/ emit-c/ diag/ emit/` with `BAYAN_TEST_TIMINGS`) comparing `BAYAN_VERIFY_OWNERSHIP=1` vs `0`. Record exact per-kind delta and inspect top slow cases in `src/emitter/` verifier if overhead exceeds 10%.
- **Step 6.2 — Shared front-end pass for `emit-c`:**
  - Analyze `tests/cases/emit-c` input sharing (how many cases share identical parsed/checked source or prefixes). If sharing covers >= 20% of `emit-c` front-end time, batch cases by shared input inside workers (`src/driver/golden.byn`), reusing the checked AST/IR and dropping it right after each input group to stay strictly below the 15 MB worker RSS cap (`bounds.byn`).
- **Step 6.3 — Local `goldencache.byn` for exported kinds:**
  - Extend `goldenCacheCaseKey` (`src/driver/goldencache.byn`) to compute keys for exported cases (`goldenExported`) by folding `tests/cases/EXPORT.tsv` hash, the case's `input.tsv` resolved file hashes, and the program source hash under `tests/cases/programs/`.
  - Bump `goldenCacheSchema` to `"golden-v2"` so stale v1 entries miss cleanly. Keep `goldenCacheWanted` bypasses untouched (never active under `CI` or `BAYAN_RESULT_CACHE=off`).
- **Step 6.4 — Whole-compiler `emit-c` cases (OD3):**
  - Contingent on owner decision OD3, either switch the 14 whole-compiler `emit-c` cases to `-O0` (in their harness build flags) or compile them via `--split-c` at `-O2`, then verify `bayan-test01` runs cold at `--jobs 8` without OOM.

## Changes by Area
| Area | Files | Phases |
|---|---|---|
| GitHub Actions workflows | `.github/workflows/ci.yml`, `release.yml`, `laws-nightly.yml`, `ddc.yml`, `editor-gate.yml`, `result-cache-nightly.yml`, `bench-nightly.yml` | 1, 1b, 2, 3 |
| CI & release scripts | `scripts/ci/changes.sh` (new), `scripts/ci/release-gates-for-tree.sh` (new), `scripts/ci/install-dotnet.sh`, `scripts/ci/install-zig.sh`, `scripts/ci/nightly-alert.sh`, `scripts/release/preflight.sh`, `scripts/release/ship.sh`, `scripts/selfhost/pre-push-laws.sh`, `scripts/selfhost/result-cache.tsv` | 1, 1b, 2, 3 |
| Shard planner tool | `tools/ci/plan-shards.byn` (new) | 3 |
| Local build & host scripts | `scripts/stage1-cache.sh`, `scripts/dev.sh`, `scripts/bootstrap-build.sh`, `scripts/test.sh`, `scripts/pinned-bayan.sh`, `scripts/hosts/run.sh`, `scripts/hosts/in-clone.sh`, `scripts/ci/llm-eval-smoke.sh` | 4, 5 |
| Compiler emitter & driver | `src/emitter/cprint/`, `src/driver/cache.byn`, `src/driver/build.byn`, `src/driver/golden.byn`, `src/driver/goldencache.byn`, `src/driver/bounds.byn`, `bootstrap/` (regenerated per `src/` change) | 3, 4, 6 |
| Docs & tests | `docs/RELEASING.md`, `scripts/ci/script-tests.test.sh`, `scripts/ci/result-cache-nightly*.test.sh`, `scripts/ci/release-gates-for-tree.test.sh` (new), `scripts/release/preflight.test.sh`, `scripts/release/release-workflow.test.sh`, `scripts/release/ship.test.sh`, `scripts/bootstrap-build-cache.test.sh`, `scripts/test-need-driver.test.sh`, `scripts/hosts/hosts.test.sh`, `src/driver/cache-t29.test.byn`, `src/driver/golden.byn` tests | 1–6 |

## Risks & Mitigations
- **Tag push skipping verification on a modified tree (Phase 1b):** Guarded by exact `HEAD^{tree}` verification in both `ship.sh tag` and `release.yml`'s `gates-reuse` job (checking a green `release.yml` `pull_request`/`workflow_dispatch` dry run for `HEAD^{tree}`, failing closed if `main` moved or a tag was pushed without a matching green dry run).
- **Shard map drops or duplicates cases (Phase 3 / Phase 2 laws):** Guarded by single membership function (`goldenShardOf`), union-equals-listing unit tests for both `plan-shards.byn` and `pre-push-laws.sh --shard`, fail-closed missing map handling, and 12-shard fallback if no timing cache exists.
- **GitHub Actions 10 GB repository cache cap (Phase 2):** Adding zig, `.NET`, NuGet, npm, and stage-1 caches increases cache footprint. Mitigation: keep `result-cache-nightly.yml`'s `prune` job pruning old timestamps, avoid timestamp suffixes in static toolchain keys so caches are written once per version bump, and monitor total cache size via `gh cache list` after Phase 2 lands.
- **Stage-1 artifact CPU portability (Phase 2):** `compiler-*` and `release-stage1-*` binaries run on other runners of the same OS/arch. Mitigation: keep `-mcpu=baseline` on `zig cc` (never `--cpu native`), matching `ci.yml`'s proven Q1322 rule.
- **Worker RSS regression (Phase 4 & Phase 6):** Parallel `--split-c` compilation or shared `emit-c` IR could raise memory usage. Mitigation: `bounds.byn` memory tests, `scripts/release/memory-gate.sh` 15 MB golden-worker bound, and `systemd-run` memory-capped runs on `wlt1`/`wp1`.
- **Stale cache hits in `projectKey` / `goldencache.byn` (Phase 4 & Phase 6):** Guarded by schema version bumps (`golden-v2`), cold-vs-warm output equality canaries, and strict CI/R13 bypass.
- **Concurrent host clones racing on LRU zig trim or shared `pinned-bayan` (Phase 5):** Guarded by advisory `flock` on `zig-cache.lock`, atomic rename-into-place in `pinned-bayan.sh`, and 2-hour recency protection before evicting active binaries.

## Coverage Check
| Req | Covered by |
|---|---|
| R1 | Phase 1: `version-check` job in `release.yml`, `windows-known-failures` cancel notice, `goldenKept`/`bench-nightly` triage |
| R2 | Phase 1: `site` artifact reuse, split `other-linux-x64`/`other-osx-arm64`, `windows-known-failures` on `ubuntu-latest`, split `zig-global` keys |
| R3 | Phase 1: `scripts/ci/changes.sh` + `changes` job in `ci.yml` |
| R4 | Phase 1: `scripts/release/preflight.sh` adding `lsan`, `filc`, `freeze-reexport` |
| R5 | Phase 1: `result-cache-nightly.yml` + `nightly-alert.sh` suite vs tracking split |
| R6 | Phase 2: `actions/cache@v5` for zig, `zig-global`, `.NET`/NuGet, npm across all release/nightly workflows |
| R7 | Phase 2: `stage1-linux-x64`/`stage1-macos-arm64` in `release.yml`, `compiler` job in `result-cache-nightly.yml` |
| R8 | Phase 2: `pre-push-laws.sh --shard`, split `laws-nightly.yml` (`nightly-modes`, `laws-shard`, `laws-green`) |
| R9 | Phase 3: `goldenShardOf`, `tools/ci/plan-shards.byn`, `BAYAN_TEST_SHARD_MAP`, `result-cache.tsv`, `timings-<rid>` |
| R10 | Phase 3: CI shard reduction (Linux 12→6, Windows 12→6, macOS 12→4) + 12-shard cache-miss fallback |
| R11 | Phase 3: OD1 (macOS PR subset) and OD2 (Plan 029 self-hosted runners) |
| R12 | Phase 4: `--split-c` Phase 2 (parallel `t9CompileSplit`, content-hashed globals, `cache stats/clean`, `bounds.byn`) |
| R13 | Phase 4: unified `<git-common-dir>` `stage1-cache.sh` across `dev.sh`, `bootstrap-build.sh`, `test.sh` |
| R14 | Phase 4: stage-0 `-O0` vs `-O1` benchmark and `bootstrap-build.sh` switch |
| R15 | Phase 4: `evals/llm` shared `BAYAN_CACHE`, path-free `projectKey`, single-pass `t5ProjectHolds` |
| R16 | Phase 5: incremental `git bundle` in `run.sh` and skipping redundant `origin` fetch in `in-clone.sh` |
| R17 | Phase 5: flocked LRU trim of `zig-cache` and `zig-local` in `in-clone.sh` |
| R18 | Phase 5: `BAYAN_PINNED_CACHE` shared across host clones |
| R19 | Phase 6: idle `wlt1` A/B measurement of `BAYAN_VERIFY_OWNERSHIP=1` |
| R20 | Phase 6: memory-bounded shared front-end pass per unique `emit-c` input |
| R21 | Phase 6: `goldencache.byn` v2 covering exported kinds locally with CI/R13 bypass preserved |
| R22 | Phase 6: OD3 whole-compiler `emit-c` build option (`-O0` vs `--split-c`) |
| R23 | Phase 1b: drop `push: branches: [main]` trigger from `.github/workflows/ci.yml` |
| R24 | Phase 1b: `gates-reuse` (`scripts/ci/release-gates-for-tree.sh`) replacing `laws-reuse` and gating all 6 verification jobs behind `github.event_name != 'push'` in `release.yml` |
| R25 | Phase 1b: single-gate `ship.sh cut <X.Y.Z>` with `--require-dev-gates` and `--preflight` opt-in flags while keeping local cut checks mandatory |
