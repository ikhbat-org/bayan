# Wave 0 — Initial Independent Codebase Audit
Status: triaged (all 6 HIGH findings fixed on dev; open follow-ups tracked)
Release: 0.5.11
Sources: subagents `06b4d92b-7f0a-4288-a5c4-e12c26f128c7`, `25809b91-3e4d-4d38-8d53-ceedb33b2db4`, `e0f2af41-ba62-41b9-9d94-08bac0879bd2` against `dev` (`958389998f`)

Three independent read-only audit subagents inspected (1) Memory & Runtime Safety, (2) Build, CI & Tooling, and (3) Compiler Correctness, Harf Asks & Spec 027 Phase 2 status. Every finding was verified directly in the source by the coordinator before landing fixes on `dev`.

---

## 1. Memory & Runtime Audit (`06b4d92b-7f0a-4288-a5c4-e12c26f128c7`)

### Full Audit Report

- **`W0-RT-1` [HIGH] `byn_panic_catch` (`Test.assertPanics`) skips `byn_context`/fiber unwind -> UAF & leaks** (`runtime/bayan-rt.c:154-162,453-464,494-520,553-570`, `src/emitter/cprint/func.byn:616-625`, `src/emitter/cprint/fiber.byn:57-83,141-155`): `byn_panic_catch_frame` only saves `byn_panic_handlers` and `byn_panic_raise_as` `longjmp`s before `byn_shield_drop_all()` (`:478`), skipping `.setContext` restore (`ctx0`), `byn_arena_free`, `byn_scope_exit`, `byn_shield_exit`, `byn_io_provide_exit`, and local drops.
  - Repro: `{ using let a = Arena(); Test.assertPanics(() => { provide allocator: a { panic("x") } }) }; var xs = [1, 2, 3]; xs.append(4)` built with `--sanitize` hits ASan heap-UAF in `byn_arena_resize` (stack UAFs also occur on `f->shield`/`f->scope`/`byn_sched_current`).
- **`W0-RT-2` [MEDIUM / HIGH] Silent `.compute` deadlock in non-debug builds** (`runtime/bayan-rt.c:12480-12492`): `byn_worker_waits` keeps worker 0 parked while `st->live_first` is non-null and any `io`/`compute` worker started.
  - Check: `scope(workers: .compute)` joining a child parked on `send()` to a full channel hangs indefinitely in `--mode safe` instead of triggering deadlock panic.
- **`W0-RT-3` [MEDIUM] `byn_mem_note` double-counting & bypasses / multi-worker overshoot** (`runtime/bayan-rt.c:218-221,3648-3666,4089,5611,8108-8110,15595`): `byn_capture_add` notes `take` before `byn_bytes_reserve` notes `grown` (triggering `byn_memory_check()` >2x early on untimed `Io.run`); raw `malloc`/`calloc` sites (`byn_channel_open` `:15595`, `byn_arena_new` `:4103`, `byn_cancel_source_new` `:15473`, `byn_worker_new` `:12242`) bypass `byn_mem_note`, and carrier-local `byn_mem_count` permits up to `N * BYN_MEM_STEP` overshoot across `N` workers.
- **`W0-RT-4` [LOW] `byn_worker_start` leaks `io[0]` + 2 wake pipe FDs per thread; arenas use `malloc`/`free`** (`runtime/bayan-rt.c:4084-4127,7749-7780,10474-10537,12508-12519,12560-12567`): `byn_worker_start` allocates `byn_worker_now` + `byn_loop_wake_open()` FDs once per calling OS thread and `byn_worker_stop` never frees `io[0]` or closes its pipes (2 FDs leaked per non-worker thread entering `Io.Evented`). `byn_arena_take`/`reset` use `malloc`/`free`, not `mmap`/`munmap` (only `BYN_FIBER_ASM` stack cache max 16 and `byn_io_map` `mmap`/`munmap`), so macOS retains freed large chunks.
- **`W0-RT-5` [LOW] `mutate.byn` / `test.byn` per-run `General` leak & interrupt scratch leak** (`src/driver/mutate.byn:1182-1197,1265,1527-1559`, `src/driver/test.byn:711-759,857-859`): `t13Run` (`Io.run` per mutant) and serial `runTest` (`workers == 0`) allocate `ProcessOutput` in `General` without an `Arena`; `poolPath` (`test.byn:857`) and `t13Workers` `dir` (`mutate.byn:1265`) lack `defer` delete on interrupt (rely on 1h `sweepStale`).
- **`W0-RT-6` [INFO / LOW] `lsp` / `mcp` / `format` bounds & stale doc items**:
  - Verified bounded: `tools/lsp/` does not exist (`bayan-lsp` is `editors/language-server/src/`, `bayan-mcp` is `tools/mcp/src/`). `bayan lsp` (`src/driver/lsp.byn:381-404`, 64 MiB cap, 64 KiB reader, per-msg `Arena`), `bayan-lsp` (`editors/language-server/src/server/server.byn:257-276`, `completionArena.reset()`), and `bayan-mcp` (`tools/mcp/src/server/server.byn:31-34`, 32-entry/128 KiB cache, timed `Io.run`) are bounded.
  - Still open: `t6EmitFunction` emits all functions in `General` (`src/emitter/cprint/program.byn:67-79`, affects `--emit-c`).
  - Stale (already fixed in code): `docs/memory-leaks.md:107` (`byn_io_read*` error frees), `:111` & `work/todo.md:820` (`test`/`mutate`/`dist` keeping frontend across `t9Build` — all use `frontend` `Arena`), `work/todo.md:27` (`format --check` 2.87 GB — fixed in `format.byn:598-625`, `layout.byn:106-195`), `:32` (`t81NoteParameterDrops` non-`move` `Owned` — `lowerdrop.byn:17`), `:34-35` (`Mutex`/`Arc` field/deep drops — `lock.byn:6-10`), `:2114` (`byn_map_clear` — `builtin.byn:484-499`), `:2119` (`fix.byn:121-185`).

### Verification & Dispositions

- **`W0-RT-1` & `W0-RT-2` — Verified & Fixed on `dev`:** Fixed on `fix/runtime-audit-high` (`d9e73db810`, expected outputs `91efe13ace`, bootstrap/driver runtime regens `ada4049f6c`, `3c635524fe`, `9141213350`, `run-c.sha256` `7d05187176`; merged at `889ab419bf`, `33697b955b`, `4fa01b70f0`). `byn_panic_catch` now saves/unwinds `byn_shield` frames and `byn_context`, and `byn_worker_waits` detects deadlocks when all started compute/I/O workers are idle with no pending events. Verified under ASan+UBSan with `tests/cases/run/assert-panics-shield-unwind.byn` and `tests/cases/run/compute-idle-deadlock-panic.byn`.
- **`W0-RT-3`..`W0-RT-6` — Verified & Tracked:** `W0-RT-3` memory-limit accounting refinements and `W0-RT-5`/`W0-RT-6` driver/emitter `General` arena follow-ups remain tracked in `work/todo.md` (`0.6.x`); `W0-RT-4` `mmap`-backed large arena chunks are scheduled in `docs/roadmap/0.7.md` (`0.7.0`).

---

## 2. Build, CI & Tooling Audit (`25809b91-3e4d-4d38-8d53-ceedb33b2db4`)

### Full Audit Report

- **`W0-CI-1` [HIGH] `bench/baseline.sh:248` `BYN_ALLOC_STATS` compiler override:** Sets `BAYAN_CC="${BAYAN_CC:-cc} -DBYN_ALLOC_STATS"` (stale comment `:17-18`): forces `cc` bypassing `t5FindCompiler()` `zig cc` fallback (`src/driver/doctor.byn:237`->`cc.byn:62`, failing `ccUnstartable` at `cache.byn:821` on zig-only hosts), switches Linux/wlt1 off `zig cc`, and breaks space-containing paths at `Fs.fileExists(cc)` (`doctor.byn:222,226`); `BAYAN_CFLAGS_EXTRA` already exists (`cc.byn:272-276,301-303`; keyed at `cache.byn:1704-1707`).
- **`W0-CI-2` [MEDIUM] `bench/baseline.sh:103-106,248-252` deleted failure logs:** Pass-2 failure warns `see $W/stats.log; alloc columns NA`, clears `stats=""`, and exits `0`, so `cleanup()` (`:104 rm -rf "$W"`) deletes `$W/stats.log` immediately and `.github/workflows/bench-nightly.yml:191` uploads nothing.
- **`W0-CI-3` [HIGH] `.github/workflows/mutation.yml:87-88,110-113` (silent failure mask):** `merge` runs under `if: ${{ !cancelled() }}` and exits `0` when `reports` is empty, masking failed shards as green (and partial shard runs still update the baseline artifact).
- **`W0-CI-4` [HIGH] `.github/workflows/mutation.yml:42,97` (wrong ref):** Scheduled cron (`:13`) checks out `$GITHUB_SHA` (`main`) instead of `dev` (unlike `laws-nightly.yml:45-47` and `bench-nightly.yml:142`).
- **`W0-CI-5` [HIGH] `.github/workflows/ci.yml:108-125,204-221` (broken cache path):** `compiler-linux-x64` and `compiler-osx-arm64` skip `zig` install when `stage1` hits (missing `|| steps.timings.outputs.cache-matched-key != ''` present in `compiler-win-x64:297-309`) even though `:138,234` run `tools/ci/plan-shards.byn` via `$s1 run` (needs `zig cc`).
- **`W0-CI-6` [MEDIUM] Spec 039 `T6.1`–`T6.2` (`BAYAN_VERIFY_OWNERSHIP`) & `in-clone.sh`:** `scripts/hosts/in-clone.sh:246` hardcodes `BAYAN_VERIFY_OWNERSHIP=1` in `golden` and `hosts.conf:8` caps `wlt1` at `10G`/6 jobs, preventing `run.sh --host wlt1 golden` A/B runs; `goldenProgram`'s key (`goldenprograms.byn:345-370`) omits `BAYAN_VERIFY_OWNERSHIP`, and `emit-c` whole-compiler harness builds OOM at `--jobs 8` under `12G`.
- **`W0-CI-7` [LOW] Nightly cron overlap & `time-budget.sh`:** `.github/workflows/bench-nightly.yml:14` and `mutation.yml:13` share `0 3 * * *`; `scripts/hosts/time-budget.sh:17` omits `BAYAN_GOLDEN_CACHE=off`.

### Verification & Dispositions

- **`W0-CI-1` & `W0-CI-2` — Verified & Fixed on `dev`:** Fixed on `fix/bench-alloc-stats` (`546feccedb` switching to `BAYAN_CFLAGS_EXTRA="-DBYN_ALLOC_STATS"` and rejecting `NA` on rebaseline; `ae9a6d7d8c` preserving `stats.log` in `bench/results/` on pass-2 failure; merged `62806a31ab`). Verified live on `wlt1` (`rc=0`, 787s); `OD5` allocation-growth bisect (`0d157fd04..de332f370`) tracked in `docs/roadmap/0.6.md` (`2ff150ed3a`).
- **`W0-CI-3`, `W0-CI-4`, `W0-CI-5` — Verified & Fixed on `dev`:** Fixed on `fix/audit-ci-workflows` (`a69d85bc2a`, merged `6c109a3335`) and `fix/mutation-checkout-test` (`bc1719534e`, merged `9f7169fbca`). `install-dotnet.test.sh` and all 95 script tests passed on `wp1`.
- **`W0-CI-6` — `T6.4` Fixed on `dev`, `T6.1` Tracked:** Whole-compiler `emitter` golden programs switched to `--mode fast --split-c` (`425e99ede4`, regen `0bfe721c87`, merged `cd0be63a44`), completing `SitesJsonMatchesTheCSharpOnEveryRunInput` in `67.06s` with 0 OOM under `12G` on `wp1` (and build-key `BAYAN_VERIFY_OWNERSHIP` caching fixed in Wave 1 `M3`).

---

## 3. Compiler Correctness Audit (`e0f2af41-ba62-41b9-9d94-08bac0879bd2`)

### Full Audit Report

- **`W0-CC-1` (= `W0-RT-2`) [HIGH] Compute worker deadlock hang (`T257`):** `runtime/bayan-rt.c:12478-12499` (`byn_worker_waits`) returns `true` on worker 0 whenever any compute worker started; no deadlock detector or watchdog (`T255`/`T256`/`T258`) existed.
- **`W0-CC-2` [MEDIUM] Generic instantiation ICE risk:** `src/semantics/generics.byn:339-344,394-430` (`instantiatingEnd`/`bindAll`) panics if a generic instance emits an error outside the allowlist when no non-generic error was reported.
- **`W0-CC-3` [MEDIUM] Syntactic module `Atomic` match:** `src/semantics/compile.byn:3682-3709` (`t11IsModuleAtomic`) matches top-level `var` by identifier `"Atomic"` before binding, turning `var x = Atomic(nonConst)` into `.notConstant` (`src/semantics/binder.byn:1670-1718`) and missing `core.Atomic(...)`.
- **`W0-CC-4` [MEDIUM] Missing module `Mutex` & `@threadLocal`:** `compile.byn:3509-3526` and `cprint/data.byn:95-110` support `var Atomic<T>` only; `compile.byn:1945-1953` rejects `@threadLocal` as `unknownAttribute` (`T251`–`T254`/`T289`/`T290` open).
- **`W0-CC-5` [LOW] Constant `f32`/`cFloat` double-rounding:** `src/semantics/express.byn:231-241` (`convert`) narrows real constant literals via `f64(f32(kReal.real))`.
- **Harf asks (`B1`–`B6`) verified against code** (`work/todo.md` & `runtime/bayan-rt.h:1169` stale):
  - `B1` (module `Atomic`/`Mutex`): `var Atomic<T>` DONE (`compile.byn:3509-3526`, `express2.byn:57-61`, `cprint/data.byn:100-110`); `var Mutex<T>` OPEN.
  - `B2` (`...` C variadics): DONE (`parser/decls.byn:1744-1776`, `calls.byn:2024-2027,2727-2765`, `cprint/expr.byn:1110-1197`, C11 promotions & nullable unwrapping).
  - `B3` (`Io.stdout.flush()`): DONE (`semantics/builtins.byn:2790-2795`, `cprint/builtin.byn:570-577`, `runtime/bayan-rt.c:808-812`; returns `void`, ignores failure).
  - `B4` (Windows `Io.Hosted` & `Signals`): DONE (`runtime/bayan-rt.c:13067-13218`, `11992-12220`); Windows `Signals` maps only `interrupt`/`terminate` (`bayan-rt.h:130`).
  - `B5` (`public const` & `List.removeFirst()`): DONE (`compile.byn:3496-3506`, `express2.byn:1475-1479`; `builtins.byn:2652-2657`, `cprint/builtin.byn:371-379`, `lowerdrop.byn:1214-1222`).
  - `B6` (`.compute` under `Io.Hosted`): DONE (`runtime/bayan-rt.c:13054,13209,15085-15091`, `cprint/expr.byn:1040-1044`, `cprint/fiber.byn:23`).
- **Spec 027 Phase 2 status:** `T259` concurrency bounds DONE (`src/driver/bounds.byn:1938-2009`, `scripts/release/memory-gate.sh:60-69`; `027-tasks.md:1022` stale); `@threadLocal`, `ModuleVarNotSynchronized`, and watchdog/slow-cancel remain OPEN.

### Verification & Dispositions

- **`W0-CC-1` (`W0-RT-2`) — Fixed on `dev`:** Deadlock detection with idle `.compute`/`Io` workers landed in `d9e73db810` (`tests/cases/run/compute-idle-deadlock-panic.byn`).
- **`W0-CC-2`..`W0-CC-5` — Verified & Scheduled:** `W0-CC-3` and `W0-CC-4` (module `var Mutex<T>`, `@threadLocal`, Spec 027 P2 tail) are scheduled in `docs/roadmap/0.6.md`; `W0-CC-2` and `W0-CC-5` are tracked in `work/todo.md`.
