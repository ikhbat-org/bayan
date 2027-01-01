# Frozen Golden Case Bundles

Release: 0.6.x (draft)
Sources: `tests/cases/FREEZE.tsv`, `scripts/ci/freeze-check.sh`, `scripts/ci/golden-commit-check.sh`, `src/driver/golden.byn`
Status: Draft (design only; pending owner ASK gate before deleting unpacked files)
Scope: Pack exported `<Class>/<case>/` subtrees under `tests/cases/{lex,sem,cli,parse}` (and optionally `emit-c`) into deterministic archives while keeping flat `.byn` goldens and `tests/cases/inputs/` untouched.

## 1. Current Footprint (`tests/cases/FREEZE.tsv`)

`FREEZE.tsv` has 58,400 lines: 2 header rows (`tag`, `export`), 14 `cases` rows (42,554 cases), and 58,384 `file` rows sorted by `LC_ALL=C` path.

| Kind | `FREEZE.tsv` lines | `file` rows | `cases` rows | Exported `<Class>/<case>` dirs | Flat `.byn`/other |
|---|---:|---:|---:|---:|---:|
| `cli` | 17–14,445 | 14,429 | 4,575 | 4,575 (14,429 files) | 0 |
| `diag-json` | 14,446–14,449 | 4 | 4 | 0 | 4 |
| `diag` | 14,450–16,095 | 1,646 | 1,646 | 0 | 1,646 |
| `emit-c` | 16,096–28,157 | 12,062 | 7,800 | 7,800 (12,062 files) | 0 |
| `emit` | 28,158–28,164 | 7 | 3 | 0 | 7 |
| `lex` | 28,165–48,297 | 20,133 | 20,101 | 20,076 (20,108 files) | 25 |
| `manifest` | 48,298–48,340 | 43 | 43 | 0 | 43 |
| `new` | 48,341–48,343 | 3 | 3 | 0 | 3 |
| `out` | 48,344–48,346 | 3 | 3 | 0 | 3 |
| `parse` | 48,347–49,645 | 1,299 | 950 | 864 (1,213 files) | 86 |
| `run` | 49,646–50,969 | 1,324 | 1,037 | 0 | 1,324 |
| `sem` | 50,970–58,316 | 7,347 | 6,349 | 6,349 (7,347 files) | 0 |
| `style` | 58,317–58,382 | 66 | 22 | 0 | 66 |
| `typed` | 58,383–58,400 | 18 | 18 | 0 | 18 |
| **Total** | **17–58,400** | **58,384** | **42,554** | **39,664 (55,159 files)** | **3,225** |

- `{lex, sem, cli, parse}` hold **31,864 exported cases / 43,097 frozen `expected.*` files** (73.8% of `FREEZE.tsv`). Adding `emit-c` brings that to **39,664 cases / 55,159 files** (94.5%).
- Flat `lex/*.{byn,tokens}` (25 cases) and `parse/*.{byn,ast}` (86 cases) are live hand-maintained goldens and remain unpacked.
- T17c (`docs/specs/019-dotnet-exit/019-tasks.md`) measured ~133k–140k tracked files total (`du` 597 MB, apparent 212 MB, pack +65.7 MiB): non-frozen per-case files (`args`, `compare`, `env`, `stdin`, `cwd`, `report`, `links`, `modes`, `os`, `section`, `input`, `input.*`, `input.tsv`, `input.byn.ref`, `input.name`) and `tests/cases/inputs/{files,trees}/` are outside `FREEZE.tsv`.

## 2. Proposed Bundle Format

Store per-family deterministic uncompressed POSIX ustar archives with sorted TSV byte-offset indexes under `tests/cases/bundles/`:

```
tests/cases/bundles/
  <kind>.expected.tar      # only frozen expected.* payloads (-text in .gitattributes)
  <kind>.expected.idx.tsv  # sorted LC_ALL=C offset + git blob id index
  <kind>.meta.tar          # non-frozen args, compare, env, os, input.*, section, ...
  <kind>.meta.idx.tsv      # sorted LC_ALL=C offset + mode + blob id index
```

- **Why uncompressed ustar (not `.tar.gz`/`.tar.zst` or `.jsonl`):** preserves raw arbitrary bytes and mixed CRLF/LF (T17f), needs zero external compression/tar libraries in `src/driver/`, preserves git delta compression, allows O(1) slice reads via `File.read(at:, to:)` (`runtime/bayan-rt.h:1019` `byn_file_read_at`), and stays inspectable with `tar -tf`/`tar -xf`.
- **Why split `expected` vs `meta`:** preserves spec 019 R14 at the path level — editing `os`, `args`, or `input.tsv` never touches `<kind>.expected.tar` or `<kind>.expected.idx.tsv`.
- **Determinism:** entries sorted `LC_ALL=C` by `<Class>/<case>/<entry>`; ustar `uid=0`, `gid=0`, `uname=""`, `gname=""`, `mtime=0`, `mode=0644` (`0755` for executable plain `input` files read by `goldenCliExecutable`).
- **Index schema (5 tab-separated columns, LF-terminated, no header):**
  `<Class>/<case>\t<entry>\t<data_offset>\t<size>\t<blob_id>` (`blob_id` is 40-hex SHA-1 or 64-hex SHA-256 matching the repo's `git hash-object` format, computed with `-text` attributes).
- **`.gitattributes`:** add `tests/cases/bundles/*.tar -text` and `tests/cases/bundles/*.idx.tsv text eol=lf`.
- **Memory bound (`docs/memory-leaks.md` rules 6, 8):** never load a whole `.tar` or `.idx.tsv` into memory. Stream `*.idx.tsv` line-by-line inside an arena per `<Class>` group (`goldenListed` pattern), and read case entries with `byn_file_read_at(offset, size)` so workers keep their 15 MB RSS bound.
- **File count reduction:** `{lex, sem, cli, parse}` exported trees collapse to **16 files** (4 families × 4 files); **20 files** with `emit-c`.
- **Tool:** new `tools/cases/bundle.byn` with subcommands `pack <kind>`, `unpack <kind> <dest>`, `verify <kind>`, `list <kind>`.

## 3. Required Changes

### 3.1 Golden Runner (`src/driver/`)
- **New `src/driver/goldenbundle.byn`:**
  - `goldenBundleExists(root, kind)` checks `tests/cases/bundles/<kind>.meta.idx.tsv` + `.expected.idx.tsv`.
  - `goldenBundleClasses(root, kind)` and `goldenBundleCases(root, kind, cls)` stream `<kind>.meta.idx.tsv` in an arena (deduplicating sorted `<Class>` and `<Class>/<case>`).
  - `goldenBundleRead(root, kind, caseKey, entry, isExpected)` checks the `BAYAN_UPDATE` overlay first, then reads `[data_offset, data_offset + size)` via `byn_file_read_at` from `.expected.tar` or `.meta.tar`.
  - `goldenBundleListEntries(root, kind, caseKey)` returns metadata/expected entry names for one case.
- **`src/driver/golden.byn`:**
  - `goldenDiscoverKind` / `goldenListed`: keep `goldenBynCases(..., flat: true)` for flat `lex/*.byn` and `parse/*.byn`; read `<Class>/<case>` from bundle when present, falling back to directory walk (`goldenExportClasses` / `goldenCliCases`) during migration.
  - `GoldenCase.input` for bundled cases uses a virtual handle `<root>/bundles/<kind>#<Class>/<case>` (or `args` suffix for `cli` when the case has an `args` entry), keeping `--golden-case` argv and `goldenHistoryKey` stable.
  - `goldenExpectedFiles`, `goldenSnapshot`, `goldenDiffer`, `goldenCompare`: route bundled expected reads through `goldenBundleRead`.
  - `goldenIsCasesDir`: recognize `bundles/<kind>.meta.idx.tsv` when `<kind>/` contains no exported subdirectories.
- **`src/driver/goldenexport.byn` & `src/driver/goldenprograms.byn`:**
  - Route `goldenCliSkip`, `goldenCliRunInputSkip`, `goldenCliLines`, `goldenArgLines`, `goldenCliStage` (plain `input`, `input.tsv`, `input.byn.ref`, `input.name`, `links`, `modes`, `env`, `stdin`, `cwd`, `report`, `compare`, `os`, `exec` mode bit), `goldenCliCheck`, `goldenProgramPlain`, `goldenProgramInput`, `goldenProgramHasTree`, `goldenProgramTree`, `goldenProgramPut`, `goldenProgramCaseWord`, `goldenProgramSections`, `goldenProgramSame`, and `goldenProgramCheck` through `goldenBundleRead` / `goldenBundleListEntries`.
  - `goldenCliStage`'s sibling `.byn` copy for `input.byn.ref` into `tests/cases/<below>` reads flat unpacked `.byn` files as today.
- **`src/driver/goldencache.byn`:**
  - Bump `goldenCacheSchema` from `"golden-v2"` to `"golden-v3"`.
  - `goldenCacheExportedKey`: hash `<Class>/<case>`'s `.expected.idx.tsv` and `.meta.idx.tsv` entry rows (plus resolved `inputs/` target hashes and `goldenCacheExportDigest`) instead of walking a case directory.
- **`BAYAN_UPDATE=1` handling:**
  - Parallel workers must never mutate shared `.tar` files in place. When `goldenUpdate()` triggers on a bundled case (in `goldenCompare`, `goldenProgramSame`, `goldenProgramCheck`), write the updated LF file to `<root>/tmp/golden-updates/<kind>/<Class>/<case>/<entry>` (or `tests/cases/bundles/.updates/`).
  - Run `bayan run tools/cases/bundle.byn -- apply-updates` serially after the test run to fold staged overrides into `<kind>.expected.tar` and `<kind>.expected.idx.tsv`, then delete the staging dir and run `scripts/ci/freeze-check.sh --write`.
  - `goldenSnapshot` inspects overlay-then-bundle so the `rewrote <path>` report stays unchanged.

### 3.2 `scripts/ci/freeze-check.sh`
- Keep `FREEZE.tsv` schema unchanged (`tag`, `export`, `cases <kind> <n>`, `file <blob> <path>`): each bundled expected entry still emits `file\t<blob_id>\ttests/cases/<kind>/<Class>/<case>/<entry>`, preserving L043 history comparison against the freeze commit.
- In `ls-tree` view mode and `--write`, when `tests/cases/bundles/<kind>.expected.idx.tsv` exists in the view:
  - Read `<Class>/<case>\t<entry>\t<offset>\t<size>\t<blob_id>` rows instead of expecting loose files under `tests/cases/<kind>/<Class>/`.
  - Verify `.expected.tar` integrity by streaming ustar headers and hashing entry payloads in one `perl`/`awk` pass against both `.expected.idx.tsv` and `FREEZE.tsv` (refuse offset/size mismatch, unsorted index, extra tar entries, missing tar entries, or duplicate keys).
  - Derive `ncdir` for `EXPORT.tsv` class counts from `.meta.idx.tsv` unique `<Class>/<case>` keys.
  - Refuse any loose exported `<kind>/<Class>/<case>/` directory coexisting with a bundle for `<kind>` after migration cutoff.
- Update `scripts/ci/freeze-check.test.sh` to cover bundled clean pass, single-byte `.expected.tar` tamper, index-vs-FREEZE mismatch, unsorted index, and `--write`.

### 3.3 `scripts/ci/golden-commit-check.sh`
- Extend `is_expected()` (lines 24–32) to accept:
  - `tests/cases/bundles/*.expected.tar`
  - `tests/cases/bundles/*.expected.idx.tsv`
- Leave `tests/cases/bundles/*.meta.tar` and `tests/cases/bundles/*.meta.idx.tsv` **non-expected**, so mixing metadata changes with `expected.*` bundle updates is still refused (spec 019 R14).
- `--expected-paths` automatically propagates this single definition to `scripts/ci/pre-commit.sh` and `.claude/worker.json` `splitCommand`.
- Note `scripts/ci/pre-merge.sh` stages `HEAD`'s `golden-commit-check.sh` and `freeze-check.sh`, so tooling support must merge to `dev` **before** the bundle-cut commit.
- No change needed to `scripts/agents/land-branch.sh` (already calls `freeze-check.sh --write`). Update `scripts/ci/golden-commit-check.test.sh`.

### 3.4 `DIVERGENCES.tsv` Handling
- Schema remains unchanged: `case\tquestion\tright\treason` (4 columns, no `pending`).
- Case keys stay `<kind>/<Class>/<case>` (or `<Class>.<Test>` / `<Class>.<Test>-<n>` in replay).
- `freeze-check.sh` populates `keys` from bundled `expected.idx.tsv` case keys identically to loose files; unknown-case checks and `pending` refusals work verbatim.
- `scripts/selfhost/reexport-check.sh` and `replay-csharp.sh` require no `DIVERGENCES.tsv` format change.

### 3.5 Other Affected Consumers
- `scripts/ci/inventory-check.sh`: count `<Class>/<case>` dirs from `.meta.idx.tsv` when bundled (runs in `pre-push.sh` and CI).
- `scripts/selfhost/reexport-check.sh`: unpack selected `<kind>/<Class>` entries into `<scratch>/tree-cases/` via `bundle.byn unpack` (or read index directly) before step 4 blob comparison; keep `FREEZE.tsv` path-level comparison verbatim.
- `scripts/selfhost/replay-csharp.sh`: materialize only the sampled `scratch`/`case` unit from `.meta.tar` + `.expected.tar` into `$w/s/`.
- `scripts/selfhost/land-export.sh`: write into staging dir, preserve `os` files, then repack `<kind>` bundles via `bundle.byn pack` when a bundle exists for `<kind>`.
- `tools/selfhost/result-cache.byn`: `keyGroups` already covers `"tests/cases"` and skips `storeDirs` (`tests/cases/inputs/{files,trees}`); scanning bundles instead of ~100k loose files speeds up key computation automatically.
- `scripts/test.sh`, `scripts/quality/coverage.sh`, `scripts/ci/nightly-modes.sh`, `scripts/release/memory-gate.sh`, `.github/workflows/ci.yml` (`--list-cases` + `plan-shards.byn`): no CLI changes required.
- `scripts/ci/input-blobs.test.sh` & `tests/cases/inputs/unrestored.txt` (2 entries): unaffected while `tests/cases/inputs/` stays unpacked.

## 4. Migration Plan & Rollback

1. **PR 1 (Tooling + dual-read, no deletions):** add `tools/cases/bundle.byn`, `src/driver/goldenbundle.byn`, dual-read hooks in `golden*.byn` + `goldencache.byn` (`golden-v3`), and bundle support in `freeze-check.sh`, `golden-commit-check.sh`, `inventory-check.sh`, `reexport-check.sh`, `replay-csharp.sh`, `land-export.sh`, and `.gitattributes`. Full suite stays green on unpacked files.
2. **PR 2 (Shadow check):** pack `{lex, sem, cli, parse}` (and `emit-c` if approved) to `tests/cases/bundles/` in CI/wp1, verify `bundle.byn verify`, `freeze-check.sh`, and full golden parity across Linux, macOS, and Windows (including the 15 MB worker RSS gate in `scripts/release/memory-gate.sh`).
3. **PR 3 (Cutover — requires explicit owner ASK gate):** commit the generated `tests/cases/bundles/*.{tar,idx.tsv}` and remove the unpacked exported `<Class>/<case>/` directories in a single golden-only commit citing this spec/task (or split metadata vs expected if `golden-commit-check.sh` requires a one-time `golden-commit-allow.txt` entry).
4. **PR 4 (Cleanup):** drop loose-directory fallback for bundled kinds once all branches rebase past PR 3.
5. **Rollback:** before PR 4, restore unpacked directories via `bayan run tools/cases/bundle.byn -- unpack <kind> tests/cases` and delete `tests/cases/bundles/<kind>.*` (or `git revert` PR 3). Dual-read code immediately executes unpacked files without regenerating anything from C#. Git history retains every pre-cutover blob indefinitely.

## 5. Deletion / Replacement Scope (ASK Gate)

No file may be deleted until the owner gives explicit approval after reviewing exact counts.

- **Frozen `expected.*` files to delete and replace with `.expected.tar` + `.expected.idx.tsv`:**
  - `lex` exported (`SelfhostLexerTests`, `SelfhostLexerCaseTests`): **20,108 files** (20,076 cases)
  - `sem` exported (all classes): **7,347 files** (6,349 cases)
  - `cli` exported (all classes): **14,429 files** (4,575 cases)
  - `parse` exported (all classes): **1,213 files** (864 cases)
  - **Subtotal (`{lex,sem,cli,parse}`): 43,097 frozen files (31,864 cases)** → replaced by **8 files** (`.expected.tar` + `.expected.idx.tsv` × 4)
  - *Optional (`emit-c` exported, all classes):* **12,062 frozen files** (7,800 cases) → replaced by **2 files**
- **Non-frozen metadata files to delete and replace with `.meta.tar` + `.meta.idx.tsv`:**
  - Exact count is NOT tracked in `FREEZE.tsv`; capture prior to the ASK gate with:
    `git ls-files tests/cases/{lex,sem,cli,parse} | grep -E '^tests/cases/[^/]+/[^/]+/' | wc -l` (subtract 43,097 for exact metadata count; include `emit-c` if approved).
- **Untouched (0 deleted):** 111 flat `lex`/`parse` cases (25 + 86), all 9 other kinds (`diag`, `diag-json`, `emit`, `manifest`, `new`, `out`, `run`, `style`, `typed`: 3,114 frozen files), `tests/cases/inputs/{files,trees}/`, `tests/cases/programs/`, `FREEZE.tsv`, `EXPORT.tsv`, `DIVERGENCES.tsv`.

## 6. Edge Cases & Verification

- **Edge cases:** case names containing spaces (`Shows 2`), non-UTF-8/CRLF bytes in `lex`, executable plain `input` files (`0755`), Windows path separators and 32,767-char argv limits, tar member names >100 bytes (must emit ustar `prefix` field or POSIX PAX `path` header — verify max path length across `FREEZE.tsv` before packing!), concurrent `BAYAN_UPDATE=1` workers (overlay avoids corruption).
- **Verification:**
  - `bundle.byn verify` passes on every bundle and reproduces `FREEZE.tsv` blob IDs 1:1 (43,097 or 55,159 entries).
  - `scripts/ci/freeze-check.sh`, `golden-commit-check.sh`, `inventory-check.sh`, `input-blobs.test.sh` and their `.test.sh` suites pass.
  - Full `scripts/test.sh` (all golden shards, `bayan`, `scripts`) on wp1/CI matches pre-bundle pass/skip counts exactly.
  - `scripts/release/memory-gate.sh` confirms golden worker peak RSS stays under 15 MB.
  - `scripts/selfhost/reexport-check.sh --seed 202647` passes with 0 failed.

## 7. Open Decisions

1. Include `emit-c` (12,062 frozen files / 7,800 cases) in the initial cutover or defer to Phase 2?
2. Per-family bundles (4 families → 16 files, simpler) vs per-`<Class>` bundles (~80–115 classes → ~320–460 files, fewer merge conflicts on `cli`/`sem` updates)?
3. Keep `tests/cases/inputs/{files,trees}/` unpacked (recommended for v1 due to `input-blobs.test.sh` + `unrestored.txt`) or bundle them in a follow-up spec?
4. Use one `scripts/ci/golden-commit-allow.txt` entry for the PR 3 cutover commit (adds `.meta.tar` + `.expected.tar` and deletes both loose sets together), or split PR 3 into two commits (meta cutover, then expected cutover)?
