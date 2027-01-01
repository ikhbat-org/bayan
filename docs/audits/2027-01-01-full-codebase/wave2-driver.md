# Wave 2 Audit — Section 2: Driver & Sabk (`src/driver/`, `src/sabk/`)
Status: in progress (fix branch `fix/w2-driver`)
Release: 0.5.11
Sources: subagent `5f79d237-6527-4e65-95a4-831eb8b1a890` (`Gemini Carbon (High)`) against `43005dca6c`

Verdict: **REQUEST CHANGES — 1 HIGH, 6 MED** (`src/driver/`: 1 HIGH, 6 MED; `src/sabk/` inspected files: 0 HIGH, 0 MED).

---

## Findings

1. **`W2-DR-1` [HIGH] `src/driver/goldencache.byn:72-104` (`goldenCacheBase`)**
   - **Issue:** Omits `BAYAN_CFLAGS_EXTRA`, and `ccHash` hashes only `compiler[0]` (not launcher args/wrappers, unlike `M2`'s `t9BayanCcStampFor`).
   - **Repro:** Run `BAYAN_CFLAGS_EXTRA="-DFOO=1" bayan test tests/cases --only run/arithmetic`, rerun with `-DFOO=2`/unset (or use `BAYAN_CC="/bin/sh tmp/wrap.sh"` and edit `wrap.sh`) → stale `(cached)` pass served.
   - **Fix:** Include `(Env.get("BAYAN_CFLAGS_EXTRA") ?? "").trimmed()` and `t9BayanCcStamp()`/`t9CompilerStamp(in compiler)` in `goldenCacheBase`; bump `goldenCacheSchema` to `"golden-v3"`.

2. **`W2-DR-2` [MED] `src/driver/cache.byn:1124-1127` (`t9CompileIn`, `timed` branch)**
   - **Issue:** `-c main.c` `Io.run` lacks `.timeout` and `.signaled` arms (present at `:1141-1149`), turning timeouts/signals into `ccUnstartable` (`BYN9106`).
   - **Repro:** Set `BAYAN_TEST_TIMINGS=tmp/t.tsv` and `BAYAN_CC_TIMEOUT_S=1` with a slow/signaled compiler → reports "cannot run the C compiler" instead of `t9TimedOut(limit)` / exit `128+s`.
   - **Fix:** Mirror the `.timeout` and `.signaled` arms from `cache.byn:1142-1149`.

3. **`W2-DR-3` [MED] `src/driver/mutate.byn:422-425` (`src/driver/cache.byn:108-113,212-216`)**
   - **Issue:** Mutation cache is placed at `<cache>/mutate` outside `cacheData()` (`<cache>/v1`), lacking `CACHEDIR.TAG` and untouched by `bayan cache clean` / `bayan clean --cache` (`docs/memory-leaks.md` rule 3).
   - **Repro:** Run `bayan test --mutate`, then `bayan clean --cache` → `<cache>/mutate/` remains.
   - **Fix:** Store under `Path.combine(cacheData(), "mutate")` and call `tagCacheDirectory(ref d)` (or also remove `mutate/` in `cacheCommand`/`cleanCommand`).

4. **`W2-DR-4` [MED] `src/driver/mutate.byn:1120,1139-1164` (`t13CacheStore`, `t13CacheTrimEntries`)**
   - **Issue:** Temp filename omits PID/random (`Io.monotonicNanos()` only); `try Fs.modified(path)` at `:1146` aborts the entire trim on one concurrent removal; trim has no `minAge` guard.
   - **Repro:** Two concurrent `bayan test --mutate` runs past 20,000 entries → race aborts trim or deletes freshly written peer entries.
   - **Fix:** Include PID/random in temp name, use `Fs.modified(path) catch continue`, and skip entries newer than 10 min (matching `t9TrimScripts`).

5. **`W2-DR-5` [MED] `src/driver/query.byn:2776` (`qWalkDir`)**
   - **Issue:** Skips `tmp`, `out`, `dist`, `build`, `node_modules` at *any* depth (e.g. `src/build/`, `src/out/`), while `semantics.fromProject` compiles them.
   - **Repro:** Edit `src/build/mod.byn` and rerun `bayan query symbols .` → stale cached index served.
   - **Fix:** Apply `tmp`/`out`/`dist`/`build` skips only at depth 0 (root), matching `walk.byn:18-24`.

6. **`W2-DR-6` [MED] `src/driver/dist.byn:654-671` (`distCopyDirectory`, called by `src/driver/bundle.byn:225`)**
   - **Issue:** Does not call `distIsLink`, so bundling `<pkg>/locales/` follows symlinks and link cycles up to `distMaxDepth`/`distMaxDirs` (`docs/memory-leaks.md` rule 1).
   - **Repro:** `bayan bundle --dev` with `<pkg>/locales/ext -> /etc` or `loop -> .` → copies symlink target into `Resources/locales/`.
   - **Fix:** Skip entries where `distIsLink(Path.combine(from, name))` is true.

7. **`W2-DR-7` [MED] `src/driver/lsp.byn:172` (`lspHandleMessage`)**
   - **Issue:** `body.contains("\"positionEncodings\"") && body.contains("\"utf-8\"")` mis-negotiates UTF-8 when `"utf-8"` appears anywhere in `initialize`.
   - **Repro:** `initialize` with `positionEncodings:["utf-16"]` and `clientInfo.name:"utf-8"` → replies `"positionEncoding":"utf-8"` and emits byte offsets.
   - **Fix:** Inspect parsed `params.capabilities.general.positionEncodings` for an exact `"utf-8"` element.

---

## Scope & Verification Notes

- **Checked:** `cache.byn`, `cc.byn`, `build.byn`, `test.byn`, `mutate.byn`, `goldencache.byn`, `dist.byn`, `bundle.byn`, `deps.byn`, `doctor.byn`, `walk.byn`, `format.byn`, `audit.byn`, `lsp.byn`, `mcp.byn`, `query.byn`, `golden.byn`, `timings.byn`, `commands.byn`, `main.byn`, `sabk/{sabk,sir/sir,ra/liveness,ra/linear,ra/lower,macho/writer,check/sound}.byn` (`src/driver/cache-t29.test.byn`, `cc-t29.test.byn`, and `runtime/bayan-rt.c` `byn_child_drop` confirmed kill-on-drop).
- **Unread slices noted by auditor:** `src/sabk/enc/*` and middle slices of `golden.byn`/`query.byn`/`bounds.byn`.
