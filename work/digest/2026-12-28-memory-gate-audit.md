# Memory-Leak Release Gate Audit (2026-12-28)

Source: `lead-gem-neon-v2u7` read-only audit (`~/.pi/workers/jobs/lead-gem-neon-v2u7/result-1.md`).

## Confirmed leaks & Rule violations

1. **P0 — `bayan lsp` (`src/driver/lsp.byn:389-396`)**: runs `lspReadMessage`, `lspHandleMessage`, and `lspFrame(reply)` directly on `byn_general` with no per-message `Arena`. Every header, body, parsed JSON string, reply, and replaced `server.documents[uri]` (`:25, 127, 290`, write-only dead state) leaks for the process lifetime. Untested by `memory-gate.sh`, `editor-gate.sh`, and `src/driver/bounds.byn`.
2. **P1 — `bayan-lsp` (`editors/language-server/src/workspace/workspace.byn`)**:
   - `open()` (`:785-803`) never checks `overBudget` (`maxFiles=2000`, `maxBytes=100 MB` only enforced in `loadFromDisk()` at `:868-902`).
   - `dropTooLarge(uri)` (`:741-751`) grows `tooLargeKeys`/`tooLargeArena` without cap or eviction.
3. **P1 — Untimed `Io.run` (`runtime/bayan-rt.c:9100`)**: `keep = timeout_ms >= 0 ? BYN_RUN_KEEP : -1`; without `timeout:`, `byn_capture_add` (`:7485`) grows via raw `realloc` (`byn_bytes_add` at `:5353`), bypassing `BAYAN_MAX_MEMORY` (`byn_mem_note` only called in `byn_general_resize:3410` and `byn_arena_grow:3830`). Driver callers include `src/driver/cc.byn:625`, `doctor.byn:312`, `bundle.byn:236`, `dist.byn:23`, `scaffold.byn:362`, `golden.byn:2189` (and `tools/hosts.byn:390,423`, `tools/llm-eval.byn:318,752,1201`).
4. **P2 — `src/driver/walk.byn`**: `bynFiles` (`:48-126`) has no file/byte/dir budget; `t6IsSkippedDirectory` (`:15-21`) omits `Library`, `target`, `out`, `build`; `packageNames` (`:168-190`) parses every `.byn` file on `byn_general` without a per-file `Arena`.
5. **P2 — Parser recursion (`src/parser/`)**: no recursion depth cap (open at `docs/memory-leaks.md:97`; `blockDepth` at `src/parser/parser.byn:69` is lint-only).

## Release-gate & CI blind spots

1. **P0 — `ci.yml` runs none of `memory-gate.sh`, `--lsan`, or `--leak-shapes`** (only `filc-linux-x64` at `:866`). Memory/leak checks run only in `release.yml:120-165`.
2. **P0 — ASan/LSan never instruments `bayan`, `bayan-lsp`, `bayan-mcp`, or `tools/`** (`scripts/hardening/sanitize.sh:144-160, 232-241` covers only `tests/cases/run/` outputs and `runtime/tests/*.c`). `--leak-shapes` silently skips off Linux (`:235`).
3. **P1 — Missing T259 phase-2 concurrency bounds** (`docs/memory-leaks.md:128-132`): `10,000 .compute spawns under limit: 8` and `100 MB through a channel from a compute child` are absent from `src/driver/bounds.byn`.
4. **P1 — Shard-1/12 golden sampling** (`memory-gate.sh:81`): shards 2–12 rely on `laws-nightly.yml`.
5. **P1 — Windows has zero memory-gate coverage** (`release.yml:133` runs only `[ubuntu-24.04, macos-15]`; Windows RSS bounds pending).
6. **P2 — Missing long-iteration RSS bounds for `Mutex`/`AsyncMutex`/`Arc`/channels/callbacks**; callback-leak reporting (`runtime/bayan-rt.c:3720+`) is `#ifdef BYN_DEBUG`-only. Stale doc entry: `docs/memory-leaks.md:107` still marks `byn_io_read*/list_dir` error paths `open, todo` though `:5214, 5234, 5280-5291, 5614-5654` already free.

## Follow-ups to verify under ASan/LSan

1. `bayan-lsp` `Workspace` teardown order (`workspace.byn:530-561`): `docs` before `arenas`, `indexArena` (`:549`) before `globalSyms`/`casesStates`/maps (`:556-561`).
2. Windows runtime error/timeout paths (`runtime/bayan-rt.c:7850-7915, 9110-9113, 9301-9325, 13448-13450`).
3. Caught-panic arena unwinding & cancelled `.compute` tasks (`runtime/bayan-rt.c:13792-14202`): 1,000-iteration ASan+LSan stress loops.
4. High-byte rows in `scripts/hardening/lsan-ratchet.tsv`: `runtime/stand-in` (88,894 B), `map-many` (32,000 B), `error-payload-shared` (10,400 B), `symbol-intern-workers` (6,400 B), `temp-stored-through-span` (4,353 B), `switch-and-query-item-views` (3,406 B).
5. Repeated `provide io:` worker start/stop & callback registry churn (`runtime/bayan-rt.c:3628, 10510-10536`).

## Proposed additions to `docs/memory-leaks.md` *Release gate*

- Add T259 phase-2 concurrency bounds + `Mutex`/`AsyncMutex`/`Arc` churn bound to `src/driver/bounds.byn` & `memory-gate.sh`.
- Extend `tests/tooling/mcp/bound.sh` to drive 2,000 requests through `"$BAYAN_EXE" mcp` (<= 8 MiB peak, < 1 MiB growth).
- Add `bayan lsp` 500×64 KB `didChange` bound in `src/driver/bounds.byn` (after fixing `src/driver/lsp.byn`).
- Automate selfhost build peak RSS baseline (+20% threshold) in `release.yml`.
- Add `bayan-lsp` open-doc & `tooLargeKeys` bounds once caps are added.
- Run `sanitize.sh --leak-shapes` in `ci.yml` on Linux + lightweight Linux LSan smoke job for `bayan-lsp` and `bayan-mcp`.
- Add Windows `peak-rss` wrapper (`PeakWorkingSetSize`/`PrivateUsage`) in `release.yml`.
