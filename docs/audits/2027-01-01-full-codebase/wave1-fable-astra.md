# Wave 1 — Fable + Astra Compiler & Runtime Audits
Status: fixed (all actionable HIGH and MEDIUM findings fixed through 43005dca6c)
Release: 0.5.11
Sources: `claude-fable-5-2` (`task-1382`, `task-1706`, `task-1869`, `task-2016`..`2019`, `task-2026`, `task-2037`) and `gpt-6.3-astra` (`task-1941`, `task-2020`)

Wave 1 ran iterative, multi-model audits combining `claude-fable-5-2` and `gpt-6.3-astra` across four sub-passes, starting from the Lawh `Callbacks.call` `BYN3305` fix (`72166688e0`) on `dev` and culminating in a 6-section full-codebase pass at `872d74784e`, with all verified `F0`–`F2`, `A1`–`A2`, `H1`–`H4`, and `M1`–`M7` fixes merged onto `fix/f1-f2-region-audit` (`43005dca6c`).

---

## Pass 0 — Fable Audit of `Callbacks.call` `BYN3305` Fix (`task-1382`)

Triggered immediately after `72166688e0` (`fix(semantics): don't falsely treat Callbacks.call as storing lambda captures into key (BYN3305)`).

- **`F0` [HIGH] Span exclusion in `t41Stores` dropped borrows carried by span elements** (`src/semantics/region2.byn:1021-1028`):
  - **Root cause:** Skipping `(argument -> this)` for *any* `.span` argument ignored element borrows (e.g. `ReadOnlySpan<string>` where a callee appends `ss[0]` into a `List<string>` field) and writable buffers (`Span<u8>` kept via `StrBuf.over(raw)`), across open public interfaces, bodyless conformers, and `Callbacks.call`. Contrast `addFailures` (`region2.byn:1572-1575`), which requires `readOnly && t41PlainValue(element)`.
  - **Fix (`dev`):** Narrowed the skip to `readOnly && t41PlainValue(element)` in `85fa64debf` (bootstrap regen `c7d655c4db`, merged `6bc83367ed`), with a `ReadOnlySpan<string>` `BYN3305` regression test in `src/semantics/region2-t29.test.byn` (verified compatible with Lawh's `ReadOnlySpan<i64>` caller).
- **Note [LOW]:** `t41Stores` (`region2.byn:956-972`) recomputes lambda summaries on each visit without `r.lambdaStores` caching (deferred optimization; diagnostics are not duplicated).

---

## Pass 1 — Fable Region & Emitter Audit (`task-1706` & `task-1869` at `e8cbcf23f0`)

- **`F1` [HIGH] `move` closure storing an argument into its own captured state is untracked (confirmed UAF)** (`src/semantics/region.byn:584-586,604,875-877`, `src/semantics/region2.byn:998-1004,1761-1767,2516-2517`):
  - **Root cause:** `region.byn:875-877` only added a lambda capture as a summary target when `storesThrough(type)` was true. Owned captures of a `move` closure (`List<ReadOnlySpan<i64>>`, `var ReadOnlySpan<i64>?`, struct) failed that check even though the boxed closure environment outlives the call, leaving `t41Record`, `findKeepingLambdas`, and `checkLambdaStores` with an empty pair list.
  - **Repro:** `var kept = List<ReadOnlySpan<i64>>(); var dyn (ReadOnlySpan<i64> -> i64 uses alloc) f = move s => { ... kept.append(s) ... }` called with `xs.span` from an inner block passed `bayan check` and read overwritten stack/heap memory (`7` instead of `41`).
  - **Fix:** `b023624ff0` (`t41KeepsCapture` marks owned captures of `move` closures as summary targets and keepers; `callBorrow` records stores into receiver) + `2aceace373` (`tests/cases/diag/region-move-closure-store.{byn,diag}`, citing `T36`).
- **`F2` [MEDIUM] Open-world `BYN3305` `ReadOnlySpan<plain>` skip ignored known storing conformers** (`src/semantics/region2.byn:1021-1033`, `src/semantics/types.byn:486-501`):
  - **Root cause:** `isBorrow` (`types.byn:486-501`) has no case for `.list`, `.map`, or generic struct instances, so `List<ReadOnlySpan<i64>>` struct fields compile (Q1444). Under open-world library checks (`bayan types .`, `includeTests: false`), `bodiesOf` returned empty for public interfaces and dropped `(arg -> this)` even when a visible conformer in the same compilation stored the span.
  - **Fix:** `9a14607961` (merged `f498289506`): added `knownBodyKeeps` / `bodiesOf(..., known: true)` to inspect known conformers before applying the open-world `ReadOnlySpan<plain>` skip, with unit coverage in `src/semantics/region2-t29.test.byn`.
- **Pass 2 follow-up notes (`task-1869` at `f498289506`):** Verified `F1` and `F2` held across trampolines, field witnesses, `.dynRef`, and `lowerkeep.byn` temporary drop order; flagged `N1` (MEDIUM: type-keyed `argumentKeeper` false positive on unrelated same-signature closures — resolved in `M6`), `N2` (LOW: standalone clean-only test path), and `N3` (LOW: pending `bootstrap/bayan.c` regen at batch end).

---

## Pass 2 — Astra Deep Region & Lowering Review (`task-1941` at `f498289506`)

`gpt-6.3-astra` built the worktree compiler, ran targeted runtime repros, and identified two new single-file UAFs plus two known `0.5.x` open-world trade-offs and the `N1` precision issue:

- **`A1` [HIGH] Cross-invocation dangling capture between owned captures of a `move` closure** (`src/semantics/region2.byn:1731-1735`):
  - **Root cause:** `storeCaptures` skipped all stores into owned captures of a `move` closure (`!storesThrough(...)`), including lending stores (`pair.lends == true`) from one owned capture (`xs.span`) into another (`views`).
  - **Repro:** Call 1 saves `xs.span` into `views`; call 2 grows `xs`; call 3 reads freed memory (`4` instead of `42`).
  - **Fix:** `5775389b3c` (guarded the owned-capture skip in `storeCaptures` with `!pair.lends`) + `1b24040660` (`tests/cases/diag/region-move-closure-capture-view.{byn,diag}`, `T36`).
- **`A2` [HIGH] Returned `string` / optional view outlives `move` closure** (`src/semantics/region2.byn:555,1757`):
  - **Root cause:** `storeCaptures` skipped `pair.target == regionResult` expecting `callBorrow` to lend the closure at the call site, but `callBorrow` only lent `recv` when `t37SpanOrDynRef(callType)` — missing `string`, `string?`, and `ReadOnlySpan<T>?` views (e.g. `move n => b.view` on a captured `StrBuf`, which freed `b` before returning).
  - **Fix:** `cb68c9cb1d` (records result-lending closures in `keepingLambdas` across `src/semantics/{ctx,region,region2}.byn` so `callBorrow` lends `recv`) + `9e4805ce45` (`tests/cases/diag/region-move-closure-view-returned.{byn,diag}`, merged `0bc2d6ed72`, `FREEZE.tsv` count `872d74784e`).
- **`A3` & `A4` [HIGH — By Design in `0.5.x`]** (`src/semantics/region2.byn:1005,1037,1456,3166`): Open-world library functions accepting `dyn ref IProc` or `ref dyn (ReadOnlySpan<i64> -> void uses alloc)` without a visible retaining conformer/keeper in the library itself. Whole-program checks catch any retaining conformer in downstream applications; explicit non-escaping/borrowed interface signatures are scheduled for `0.6.x`.
- **`A5` [MEDIUM]** (`src/semantics/region.byn:603,652`): Same as Fable `N1` — fixed as `M6` below.

---

## Pass 3 — 6-Section Fable + Astra Full-Codebase Audit (`872d74784e` → `43005dca6c`)

Six parallel workers audited the full codebase at `872d74784e`:
- Section 1 (Frontend: `src/lexer/`, `src/parser/`): `claude-fable-5-2` (`--key audit-frontend`, `task-2016`) — **1 HIGH (`H1`), 1 MED (`M1`)**
- Section 2 (Driver: `src/driver/`): `claude-fable-5-2` (`--key audit-driver`, `task-2017`) — **0 HIGH, 3 MED (`M2`, `M3`, `M4`)**
- Section 3 (Semantics Types/Effects: `src/semantics/` excl. `region*`): `claude-fable-5-2` (`--key audit-sem-types`, `task-2018`/`2037`) — **0 HIGH, 1 MED (`M5`)**
- Section 4 (Emitter: `src/emitter/`): `claude-fable-5-2` (`--key audit-emitter`, `task-2019`) — **0 HIGH, 0 MED** (9 ASan probes clean)
- Section 5 (Region & Ownership: `src/semantics/region*.byn`): `gpt-6.3-astra` (`--preset deep`, `task-2020`) — **3 HIGH (`H2`, `H3`, `H4`), 1 MED (`M6`)**
- Section 6 (C Runtime: `runtime/`): `claude-fable-5-2` (`--key audit-runtime`, `task-2026`) — **0 HIGH, 1 MED (`M7`)**

### HIGH Findings & Fixes (`H1`–`H4`)

1. **`H1` [HIGH] Unbounded recursion and quadratic fix strings in cast parsing** (`src/parser/exprs.byn:510-537`, `parsePrefixed`):
   - **Trigger:** Recursive `parsePrefixed` call at `:519` lacked an `enterDepth()`/`leaveDepth()` guard and built a fix string from the remaining operand text at every level (`(a)` × 2,000 → 260 MB RSS / 2s with no `BYN1305`; N=60,000 → >13 GB).
   - **Fix:** `c5074ac040` (`enterDepth`/`defer leaveDepth` guard on cast branch in `src/parser/exprs.byn`) + `6617b6b8c2` (`tests/cases/diag/parse-cast-nesting-too-deep.{byn,diag}`, `T36`).
2. **`H2` [HIGH] `move` closure capture-to-`ref`-parameter escape** (`src/semantics/region2.byn:1751-1755,1796-1798`):
   - **Trigger:** `move (ref sink) => { sink.append(xs.span); xs.append(4) }` slipped past both `storeCaptures` (`to < 0`) and `checkLambdaStores` (`source >= first`), leaving `sink[0]` dangling after reallocation.
   - **Fix:** `c1b3673d26` (`checkLambdaStores` rejects lending pairs from an owned capture to a `ref` parameter with `BYN3305`) + `20612d5cb6` (`tests/cases/diag/region-move-closure-ref-store.{byn,diag}`, merged `877ff0cf8c`).
3. **`H3` [HIGH] `move` closure error-payload escape** (`src/semantics/region2.byn:1610,1754`):
   - **Trigger:** A failing `move` closure executing `fail Bad.text(b.view)` on a captured `StrBuf` did not lend the closure receiver into `regionError` / `r.failed`, allowing `catch (e)` to retain a dangling view past closure drop.
   - **Fix:** `bc6025cb6e` (`KeepingLambda.failLends` in `ctx.byn`, recorded in `findKeepingLambdas` in `region.byn`, and lent into `r.failed` in `callBorrow` in `region2.byn`) + `a9fb202999` (`tests/cases/diag/region-move-closure-error-view.{byn,diag}`, merged `c8fd2a6ce9`).
4. **`H4` [HIGH] Same-aggregate self-borrow discarded** (`src/semantics/region2.byn:2559,2797`):
   - **Trigger:** On an aggregate `a` holding both `xs: List<i64>` and `views: List<ReadOnlySpan<i64>>`, `a.views.append(a.xs.span)` followed by `a.xs.append(...)` discarded the loan because `t41StoreBorrow` / `t41RecordLends` skipped equal owner/holder and `source == target`.
   - **Fix:** `5c38408189` (refuses a view of an aggregate's own storage kept in the same aggregate in `region2.byn`) + `004e1000a6` (`tests/cases/diag/region-same-aggregate-view.{byn,diag}`, merged `d802838b8a`, `FREEZE.tsv` bump `1b69c9df27`).

### MEDIUM Findings & Fixes (`M1`–`M7`)

1. **`M1` [MEDIUM] Super-quadratic left-deep `||` flattening in pattern lint** (`src/parser/lints.byn:174-206`, `src/parser/exprs.byn:173-175`):
   - **Trigger:** `noteLogicalBinary` re-flattened the entire left `||` subtree on every binary step without a depth guard (`40k ||` took 23s vs 0.1s for `300k +`).
   - **Fix:** `61981e4340` (incremental logical-or chain accumulation in `exprs.byn` and `lints.byn`) + `8fec765d6e` (`tests/cases/diag/style-conditions-patterns-long-chain.{byn,diag}`, merged `d39783669b`).
2. **`M2` [MEDIUM] Stale script cache when `BAYAN_CC` flags or wrapper change** (`src/driver/cache.byn:2007-2016`, `t9CompilerHolds`):
   - **Trigger:** Script cache keys used `cc: false`, and `t9CompilerHolds` checked only `t9CompilerStamp` (which skipped flags and wrapper arguments), recalling a stale binary after `BAYAN_CC="clang"` → `BAYAN_CC="clang -m32"`.
   - **Fix:** `911b816a18` (fingerprints explicit `BAYAN_CC` command, mtime, size, and SHA-256 in cache identity and `t9CompilerHolds`; tested in `src/driver/cache-t29.test.byn`, merged `39d67f1ff8`).
3. **`M3` [MEDIUM] `BAYAN_VERIFY_OWNERSHIP=1` bypassed on a build-key cache hit** (`src/driver/cache.byn:1671-1710`, `t9KeyHead`):
   - **Trigger:** `t9KeyHead` omitted `verify-ownership`, so running `BAYAN_VERIFY_OWNERSHIP=1 bayan build proj` after a normal build hit cache and exited 0 without running the ownership verifier.
   - **Fix:** `911b816a18` (includes `"verify-ownership"` in `t9KeyHead` when `BAYAN_VERIFY_OWNERSHIP=1`; tested in `src/driver/cache-t29.test.byn`, merged `39d67f1ff8`).
4. **`M4` [MEDIUM] Untimed `Io.run` in `bayan cc` buffers unbounded child output** (`src/driver/cc.byn:697`):
   - **Trigger:** `ccCommand` invoked `Io.run` without `timeout:`, buffering arbitrarily large stdout/stderr in memory and never killing a hung C compiler.
   - **Fix:** `911b816a18` (bounds `ccCommand`'s `Io.run` with `t9CompileTimeout()` and `.timeout` handling; tested in `src/driver/cc-t29.test.byn`, merged `39d67f1ff8`).
5. **`M5` [MEDIUM] Effectful interface getter witness in `pure` generics/`dyn` (Q187)** (`src/semantics/effects.byn:455,938,393`):
   - **Trigger:** Interface property requirements carry no `uses` clause in the language grammar, and `effects.byn:455` skips `BYN6005` on interface getters per settled decision Q187 (`docs/decisions/2026-11-14-004-answered-questions.md:169`).
   - **Fix:** `aadebedc9f` + `8fec765d6e` (cited Q187 directly on the witness skip in `src/semantics/effects.byn` and locked behavior with `tests/cases/diag/effect-interface-getter-q187.{byn,diag}`, merged `d39783669b`).
6. **`M6` [MEDIUM] Parameter-type-only `keepingLambdas` false positives (`N1` / `A5` / `A2`)** (`src/semantics/region.byn:603-665`, `region2.byn:1005,3189`):
   - **Trigger:** Matching `keepingLambdas` solely by parameter types caused a storing/lending `move` closure to trigger spurious `BYN3305`/`BYN3306` diagnostics on unrelated read-only closures sharing the same parameter signature.
   - **Fix:** `c98cdab00f` (added per-lambda lending bitmask `Ctx.lambdaLends` and monotonic per-local closure provenance `Regions.closureLambdas` across `ctx.byn`, `region.byn`, and `region2.byn`, falling back to signature matching only on unknown/dynamic callees) + `e0bdeffb3e` (`tests/cases/diag/region-move-closure-same-signature.{byn,diag}`, merged `f9bf1e88b4`).
7. **`M7` [MEDIUM] Cancel-cell spin lock held across re-entrant inbox drain** (`runtime/bayan-rt.c:15546-15577`):
   - **Trigger:** `byn_cancel_cell_local` and `byn_cancel_cell_cancel` called `byn_scope_cancel` → `byn_fiber_cancel` → `byn_worker_drain()` while holding non-recursive spin lock `c->lock`, permitting ABBA deadlock across two cells or single-cell self-deadlock with >8 workers.
   - **Fix:** `5cc4f575f6` (snapshots and detaches local scopes under `byn_cell_lock`, releases `c->lock` before invoking `byn_scope_cancel` / `byn_worker_drain()`, and regenerates `src/driver/runtime.byn`) + `e637bf66ad` (`tests/cases/run/cancel-source-drain-reentrant.{byn,stdout}`, merged `43005dca6c`). *(Note: remaining `c->handles` atomic load and under-lock `byn_worker_post_msg` edge case caught in Wave 2 `W2-RT-4` and fixed in `d42d519042a`.)*
