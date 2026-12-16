# 038 — Plan
Spec: ./038-spec.md
Status: draft
Release: unscheduled (proposed 0.5.7 for R1–R4, 0.5.8 for R5–R6)
Sources: `./038-spec.md`; `docs/bayan-spec.md` §18, §18.1; `src/emitter/cprint/program.byn`; `src/semantics/compile.byn`; `lib/std/`

## Approach

Deliver the six FFI callback, pointer, and run-loop capabilities in two staged slices so Lawh P8
(macOS live-resize / IME callbacks) and Milestone 5 (Windows UIA COM vtables) unblock without
waiting on the full Spec 027 Phase 2 scheduler bridge:

1. **R1 — `std.ffi.Registry<T>` (`lib/std/ffi/registry.byn`):**
   A generational slab keyed by an opaque copyable `Handle` (`u64`: upper 32 bits generation ≥ 1,
   lower 32 bits 1-based slot index). `Handle { raw: 0 }` (an unset C ivar or NULL-converted key)
   always misses safely (`null` / `false`), and freed slots increment their generation so stale C
   handles can never alias a newly inserted object. Thread-safe callers wrap it in `Mutex<Registry<T>>`.
2. **R2 — `p.value` read/write through `@cLayout` `T*` inside `unsafe`:**
   Extend semantic checking (`src/semantics/`) and C emission (`src/emitter/cprint/`) so a non-null
   `T*` whose pointee is a `@cLayout` struct or C primitive supports `.value` read and `.value = v`
   write strictly inside `unsafe { ... }`, with a `diag/` test for use outside `unsafe` and a `run/`
   test for round-trip reads/writes.
3. **R3 — `@exportC` panic containment:**
   Wrap every emitted `@exportC` wrapper in `t6ExportWrapper` (`src/emitter/cprint/program.byn`)
   with a runtime C-ABI panic barrier (`byn_export_c_enter` / `byn_export_c_leave` in
   `src/driver/runtime.byn`) so a Bayān panic inside an exported callback logs its diagnostic and
   aborts deterministically rather than unwinding across AppKit/CoreText/Win32 frames.
4. **R4 — C function-pointer type (`extern "C" fn(...) -> R`, Q1379):**
   Add a non-capturing C function-pointer type to the parser, type system (`src/semantics/types.byn`),
   `@cLayout` field check (lifting BYN2890 for `extern "C" fn` while keeping BYN2890 for Bayān
   closures), and C emitter (`R (*name)(...)`), enabling COM/UIA vtables and C callback registration.
5. **R5 — Native run-loop wake hook (`byn_loop_set_wake_cb`):**
   Add an optional C callback registration hook in the Spec 027 runtime scheduler so ready fibers or
   `.compute` completions wake `CFRunLoopSourceSignal` / `PostMessageW` / `eventfd`, plus a
   non-blocking `runReady()` step callable from host UI loops.
6. **R6 — Cooperative `.compute` cancellation & `uses blocks`:**
   Expose `Task.isCancelled()` inside `.compute` jobs (backed by the scope's atomic cancel flag) and
   add `@blocks` / `uses blocks` checking for blocking `extern c` functions called from UI/fiber code.

## Alternatives Rejected

- **Raw pointer casts (`bitcast`) from C ivars to Bayān references:** unsound across moves, drops,
  and stale callbacks after `dealloc`. A generational `Handle` in `std.ffi.Registry<T>` guarantees
  zero-init safety and deterministic stale-handle rejection.
- **Unwinding C++ / SEH exceptions across `@exportC`:** undefined behavior across C/ObjC/Win32
  frames; deterministic containment/abort is portable across macOS, Linux, and Windows.

## Verification

- R1: `lib/std/ffi/registry.test.byn`, `tests/cases/run/ffi-registry.byn`, `scripts/ci/std-source.test.sh`,
  and `scripts/ci/std-naming-lints.test.sh`.
- R2–R4: targeted `run/` and `diag/` golden cases per requirement, tested on macOS, Linux (wp1),
  and Windows (wlt1).
- R5–R6: runtime C tests and `run/` concurrency/cancel golden cases.
