# 036 — Leak-Free by Construction: Closing the Remaining Ownership Gaps
Status: draft
Release: unscheduled (proposed 0.5.7 / 0.6, sequenced with spec 033)
Sources: `docs/memory-leaks.md`; `docs/handoffs/2026-12-16-leaks-report.md`; `docs/decisions/2026-12-16-030-arena-release-reverted.md`; `docs/specs/033-owned-text/033-spec.md`; Q31, Q311, Q1317, Q1329 in `docs/bayan-questions.md`.
Created: 2026-12-16

## Problem
Bayān guarantees deterministic, GC-free memory management without manual `free`, yet LeakSanitizer and
runtime audits through `v0.5.6` showed that valid, safe Bayān programs can still leak memory in four
structural ways:

1. **Unowned `string` allocations on `General` (Q31 / spec 033):** `string` is a copyable `(ptr, len)`
   slice backed by `context.allocator`. When running on `General` (the default in `main` and in fibers
   that cannot take a child arena), every interpolation, `readLine`, or `ProcessResult.stdout`/`stderr`
   allocates without a matching drop.
2. **Non-unique `Arena` handles (decision 030 / Q1317):** Because `Arena` is copyable, automatic scope-exit
   `byn_arena_free` caused use-after-free when an arena was copied or returned, so auto-release was
   reverted. Programs that create an `Arena` without explicitly calling `free()` leak the arena slabs.
3. **Runtime handles inside aggregates (`Mutex`, `AsyncMutex`, `Arc`, `CancelSource`, `Child`,
   `ChildStdin`, `ChildReader`, `Sender`, `Receiver`, `Channel`):** Local handle variables are dropped via
   `t81NoteDrop`, and `Owned<dyn I>` / `List` / `Map` have recursive derived release helpers
   (`ltree.ownsHeap` + `ldReleaseHelper`), but runtime handles stored in struct fields, `List`/`Map`
   elements, or `T?` optionals are not yet walked by `ldReleaseHelper`.
4. **Error-union payload fields (Q311):** When an error variant carries heap-owning payloads (e.g.
   `List`, `Map`, `Owned<dyn I>`, or spec 033 `Text` in `IoError.signaled(stdout:, stderr:)`), exiting a
   `catch` block or dropping an error value does not release the payload's storage.

## Goals
- Safe Bayān programs without reference cycles cannot leak memory by construction: every heap allocation
  is either owned by a unique/droppable value or scoped to a lexically bounded `Arena`.
- Unify all heap-owning drops (`List`, `Map`, `Owned<dyn I>`, runtime handles, `Text`, `Arena`, error
  payloads) under a single derived-drop mechanism (`ltree.ownsHeap` + `ldReleaseHelper`).
- Eliminate the LSan ratchet rows that currently exist only because of these four gaps.

## Non-goals
- Tracing garbage collection or runtime cycle collection.
- Changing C FFI pointer ownership rules (`unsafe` blocks remain responsible for foreign pointers).

## Requirements

### R1 — Unified recursive drop for all runtime handles (0.5.7)
- Extend `ltree.ownsHeap` and `ldReleaseHelper` in `src/emitter/` to recognize every runtime handle type
  (`Mutex`, `AsyncMutex`, `Arc`, `CancelSource`, `Child`, `ChildStdin`, `ChildReader`, `Channel`,
  `Sender`, `Receiver`, `Task`).
- Structs, unions, optionals (`T?`), `List<T>`, and `Map<K, V>` containing any runtime handle
  automatically emit recursive release calls on scope exit, reassignment, `List.clear()`, `Map.clear()`,
  `Map.remove()`, and `List.removeAt()`.
- `Owned<dyn I>` passed by value to a function parameter without `move` is released by the callee at
  function exit (`src/emitter/lowerchannel.byn`), closing the parameter-drop gap.

### R2 — Unique `Arena` with deterministic scope-exit release (0.5.7 / 0.6)
- Promote `Arena` to a `unique` handle (same move/borrow rules as `Child` and `CancelSource`):
  - Copying an `Arena` is a compile-time error (`BYN3xxx`); ownership transfers only via `move` or return.
  - Borrowing an `Arena` for `with allocator: arena` or `ref` parameters does not transfer ownership.
  - Scope exit of the owning binding emits `byn_arena_free` unless moved out or returned.
- Re-enables safe automatic arena release without the UAF that caused decision 030's revert.
- *Implemented 2026-12-18 (0.5.8):* `.arena` in `isUniqueHandle`, `t81Droppable` and `ltree.ownsHeap`; the drop is
  `bynh_arena_drop` (null: nothing), so the `using`-only `.freeArena` cleanup is gone and every owning binding, `move`
  parameter, struct field or collection element frees its arena once. Copies are the existing BYN2780 (use after move
  BYN2781); data from an arena cannot outlive it: escaping the arena local's block is BYN3002/BYN3003 (region depth of
  the arena local, `t41AllocatedFrom`), and `move` of the arena ends every borrow into it (BYN3006). Cases:
  `run/arena-unique-drop`, `diag/arena-copy`, `diag/arena-use-after-move`, `diag/arena-moved-while-borrowed`,
  `diag/arena-outlives-provide`; bound `arena-let-no-leak` in `src/driver/bounds.byn`.

### R3 — Error-union payload release (0.5.7 / 0.6)
- Any error union whose variants contain at least one `ownsHeap` field gets a generated
  `byne_drop_<id>(err)` helper.
- Exiting a `catch (e)` handler, overwriting an error binding, or discarding a fallible result emits the
  error payload drop (skipping fields that were moved out inside the `catch` body).

### R4 — Owned `Text` + scoped default allocation (0.6, coordinates with spec 033)
- Implement spec 033 (`string` borrows, `Text` owns) across `std` (`Io.readLine`, `ProcessResult`,
  `Path`, string interpolation, `StrBuf.toText()`).
- Ensure `string` can only be produced from string literals, slices of existing buffers, or an explicit
  `Arena` allocator — never silently leaked onto `General`.

### R5 — Child-arena eligibility completeness (0.5.7)
- Keep `t68Writable` (`src/semantics/region2.byn`, delegated from `src/emitter/cprint/fiber.byn`) synchronized with every
  concurrency handle whose internal synchronization or send path relocates values out of the fiber's child arena, so
  streaming fibers never fall back to `General` unnecessarily.
- *Audited & completed 2026-12-30 (0.5.10 Wave 2.4):* audited all 15 `HandleKind` variants, `BuiltinKind` value types,
  and `.unionType`. Added `t68Shape` relocation check for `.mutex`/`.asyncMutex`, explicit writable handling for
  `.mutexGuard`/`.asyncMutexGuard`/`.reserved`/`.registration`, recursive `.arc` check, immutable value builtins
  `.uptime`/`.symbol`, and `.unionType` field walk. Covered by `src/emitter/cprint/fiber-t29.test.byn` and
  `tests/cases/run/fiber-own-arena-handles.byn`.

## Implementation Order
1. **Phase 1 (0.5.7, non-breaking):** R1 (unified runtime-handle recursive drops + `Owned<dyn I>` param
   drop), R3 for existing `ownsHeap` error payloads (`List`/`Map`/`Owned`), and R5 audit.
2. **Phase 2 (0.5.7 / 0.6):** R2 (`unique Arena` + scope-exit `byn_arena_free`).
3. **Phase 3 (0.6):** R4 (spec 033 `Text` migration) + R3 for `Text` error payloads + full LSan ratchet
   burn-down toward zero.

## Acceptance Criteria
- Every requirement R1–R5 has dedicated `tests/cases/run/` golden cases verified with **0 leaked bytes**
  under both Linux LeakSanitizer (`scripts/hardening/sanitize.sh`) and macOS `leaks --atExit`.
- `scripts/hardening/lsan-ratchet.tsv` shrinks monotonically with each phase; Phase 3 targets 0
  non-intentional rows.
