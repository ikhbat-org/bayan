Status: record, 2026-12-16
Release: unscheduled
Sources: `fix/leaks-and-build` commits `20416d7bf1..63b346a3d0`; CI runs `49707023313` and `49712304334`; `docs/handoffs/2026-12-16-leaks-report.md`; `docs/decisions/2026-12-16-031-release-gates-filc-fibers-leakcheck.md`; `docs/specs/036-leak-free-by-construction/036-spec.md`.

# Session Report — Memory Leaks, Fil-C Gate, CI/Build Hardening & Architecture Map (2026-12-16)

## 1. Summary of All Changes Landed (`fix/leaks-and-build`)

```mermaid
flowchart LR
    A["LSan & Runtime Audit"] --> B["9 runtime/tests/*.c<br/>+ 2 bayan-rt.c fixes"]
    A --> C["Emitter Fixes<br/>fiber.byn · builtin.byn · lowerchannel.byn"]
    D["Fil-C & CI Gates"] --> E["filc.sh default report<br/>actions/cache@v5<br/>env-check preflights"]
    C --> F["Bootstrap & Goldens<br/>bootstrap/bayan.c + 13 emit snapshots"]
    E --> G["CI Run 49712304334<br/>0 failures · 0 warnings"]
    F --> G
    H["Dev UX & Architecture"] --> I["scripts/dev.sh<br/>bayan-architecture.md + SVG<br/>Spec 036"]
```

### 1.1 Memory Leak Fixes
| Component | Root Cause | Fix | Verification |
|---|---|---|---|
| `runtime/tests/*.c` (9 files) | C test drivers allocated on `&byn_general`/`malloc` without freeing (`~5.5 MB` on CI LSan). | Freed buffers or switched to `byn_arena` in all 9 drivers (`io-read-presize`, `runtime-properties`, `path-relative-cases`, `batch-cmdline`, `strbuf-grow`, `executable-path`, `stdin-waiters-threads`, `interrupt`, `child-io`). | `scripts/test.sh --only runtime` PASS; macOS `leaks --atExit` = **0 leaks**. |
| `runtime/bayan-rt.c` | `byn_channel_open` leaked on partial OOM; `byn_io_list_dir` leaked accumulated entry strings on error paths (POSIX & Windows). | Added cleanup before panic in `byn_channel_open` and `byn_list_dir_free` on all error returns in `byn_io_list_dir`. | `runtime` suite PASS; `bootstrap/bayan-rt.c` synced. |
| `src/emitter/cprint/fiber.byn` (`t68Writable`) | Fibers taking `Child`, `ChildStdin`, `ChildReader`, or `Channel<T>`/`Sender<T>` fell back to `General` instead of child arenas (`~738 KB` leak in `run/ide-p2-streams`). | Exempted `Child`, `ChildStdin`, `ChildReader`, and `Channel<T>`/`Sender<T>` whose item has `t68Shape >= 0` (relocated into slot arenas on send). | All 3 fibers in `ide-p2-streams` now run in child arenas; all 12 `linux-x64` golden shards PASS. |
| `src/emitter/cprint/builtin.byn` (`.mapClear`) | `Map.clear()` zeroed table metadata without releasing live heap-owning keys/values. | Emit `bynh_clear_<key>` releasing live keys/values where `ltree.ownsHeap` is true before `byn_map_clear(&m->h)`. | New golden `tests/cases/run/map-clear-heap-values.byn`; macOS `leaks --atExit` = **0 leaks**. |
| `src/emitter/lowerchannel.byn` (`t81LowerAttach`) | `scope(cancel: x.share())` attached a temporary `CancelSource` without dropping it. | Spill non-borrowed cancel expressions into a temp local, attach, and emit `t81Drop` on the temp. | 50-iteration stress test under macOS `leaks --atExit` = **0 leaks**. |

### 1.2 Fil-C Gate, Build Preflight & CI Fixes
- **`scripts/hardening/filc.sh` & `filc.test.sh`:** Unchecked fiber-stub cases (`fibers are not supported on this target`) are visibly reported and excluded without failing exit 3 by default (`--strict-fibers` retains strict exit 3); fixed `--compiler` failure reporting skipping `env-check:`. All 34 `filc.test.sh` assertions pass.
- **Upfront preflight checks:** Added `scripts/hosts/env-check.sh --zig --cc` preflight to `scripts/dist.sh` and `scripts/release/memory-gate.sh` so missing or mismatched tools fail fast before taking locks or starting long builds.
- **Deterministic cache keys:** Added `.zig-version` to all 3 `ci.yml` stage-1 cache keys and added `zig version` to `scripts/bootstrap-build.sh`'s `stage1-cache.sh` identity string (warm rebuild verified at **0.60s**).
- **CI warnings eliminated:** Upgraded `actions/cache@v4` (and `restore`/`save@v4`) to `@v5` across `.github/workflows/{ci,bench-nightly,result-cache-nightly}.yml` — eliminating all 3 Node.js 20 deprecation warnings.
- **Bootstrap & emitted-C goldens:** Synced `bootstrap/bayan-rt.{c,h}`, regenerated `bootstrap/bayan.c`, and updated all 13 emitted-C golden snapshots + `FREEZE.tsv`. Verified `scripts/ci/bootstrap-check.sh` passes locally and in CI (`49712304334`).

### 1.3 New Developer Experience & Visual Docs
- **`scripts/dev.sh`:** Single ergonomic CLI for humans and AI agents (`doctor`, `build`, `test`, `leaks`, `regen-bootstrap`, `check`, `worktrees`).
- **`docs/bayan-architecture.md` + `docs/diagrams/bayan-overview.svg`:** Visual architecture & contributor guide with SVG overview and 5 Mermaid diagrams (compiler pipeline, memory model, fiber concurrency, build/cache/CI, product ecosystem).
- **`docs/specs/036-leak-free-by-construction/036-spec.md`:** Formal spec closing the remaining 4 language-level leak gaps (R1 unified runtime-handle drops + `Owned<dyn I>` param drop, R2 `unique Arena`, R3 error-union payload drops, R4 spec 033 `Text`, R5 child-arena completeness).

---

## 2. Worktree Hygiene & Safe Archiving

- **Merged into `dev`:** `docs/session-2026-12-16` fast-forwarded cleanly (`66bf9145c3`).
- **Removed (10 merged/superseded worktrees):** `docs-session-1216`, `docs-session-1213`, `review-fix-1213-2`, `string-frees-hold`, `worker-b037fix345`, `worker-mem036`, `worker-mem036b`, `worker-filc-marker-056`, `worker-lsan-skip-056`, `contract-diff-manifest`.
- **Archived via git tags before any cleanup (`archive/2026-12-16/<name>`):** `worker-ffi-023`, `worker-site-type-first`, `worker-p020-t31`, `worker-sync027-1209`, `trial-027-wlt1`, `bisect-symlink` (verified all relevant changes from these branches are already in `dev`).

---

## 3. Updated Development & Release Workflow

```mermaid
flowchart TD
    DEV["1. bash scripts/dev.sh doctor & build<br/>(0.6s warm cache)"] --> CODE["2. Implement change in src/ or runtime/"]
    CODE --> TEST["3. bash scripts/dev.sh test &lt;selector&gt;<br/>bash scripts/dev.sh leaks &lt;case.byn&gt;"]
    TEST --> BOOT["4. If src/ or runtime/ changed:<br/>bash scripts/dev.sh regen-bootstrap"]
    BOOT --> CHK["5. bash scripts/dev.sh check<br/>(bootstrap-check + docs/check)"]
    CHK --> PR["6. Commit code first, then expected goldens<br/>(spec 019 R14) & push to CI"]
    PR --> REL["7. Merge to dev -> reconcile chore/release-0.5.6 -> tag"]
```
