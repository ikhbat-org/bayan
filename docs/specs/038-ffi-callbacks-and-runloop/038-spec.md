# 038 — FFI Callbacks, C Function Pointers & Native Run-Loop Bridge

Status: draft
Release: unscheduled (proposed 0.5.7 for R1–R4, 0.5.8 for R5–R6; unblocks Lawh P8 & Milestone 5)
Sources: `docs/bayan-spec.md` §18, §18.1; Q1379 (owner 2026-12-12); `/Users/sy/Developer/ikhbat.org/coordination.md` (Lawh P8 callback backend & Windows UIA); Lawh `docs/specs/013-responsive-ui/013-spec.md` & `docs/architecture/001-platform-boundary.md`; `docs/specs/027-concurrency/027-spec.md`

## Problem

Bayān's FFI (Spec 023) lets Lawh call into macOS AppKit/CoreText, Win32, and Linux C libraries,
**but four missing boundaries prevent native UI apps from behaving like first-class desktop apps**:

1. **No safe callback state & dereference:** AppKit's `drawRect:` (live-resize redraw) and
   `insertText:` (IME) invoke a C function pointer (`IMP`) passing a native view object. Without the
   `§18.1` handle registry (`K?` nullable key lookup) and `p.value` dereference inside `unsafe`,
   Lawh cannot safely dispatch native callbacks back to a Bayān window (live resize freezes the old
   frame until the drag ends).
2. **No panic barrier across C frames:** an unhandled Bayān panic inside an `@exportC` callback must
   never unwind through AppKit, CoreText, or Win32 frames (undefined behavior).
3. **No C function-pointer type (Q1379):** `@cLayout` structs refuse Bayān function fields
   (BYN2890), blocking Windows UIA / COM vtable calls needed for Lawh Milestone 5.
4. **No run-loop bridge or `.compute` cancellation (Spec 027 Phase 2):**
   - Bayān's fiber scheduler runs its own poll loop and cannot yield to / wake from AppKit's
     `NSRunLoop` or Win32's `MsgWaitForMultipleObjects`, forcing Lawh to poll.
   - Jobs spawned on `.compute` receive no `CancelToken`, so a cancelled `.replace` search/layout
     job runs to completion instead of stopping early (Lawh 013 B4).
   - Blocking C calls are not marked (`uses blocks`), so a slow C call on the UI thread can starve
     fibers without a compile-time warning or runtime watchdog.

## Goals

- Enable zero-jank native desktop UIs (live resize, IME, menus, Windows UIA) written in pure Bayān
  with thin C/ObjC shims compiled by `bayan cc` (Spec 034).
- Guarantee memory safety and deterministic abort/containment at every C ↔ Bayān callback boundary.
- Let Bayān fibers coexist natively with OS UI event loops and cancel `.compute` jobs cooperatively.

## Requirements

- **R1 — Handle registry (`§18.1`) with nullable key lookup (`K?`):**
  Provide `std.ffi.Registry<T>` (thread-safe, generational integer key `u64` / opaque handle) with
  `insert(move T) -> Handle`, `get(Handle) -> ref T?`, and `remove(Handle) -> T?`. An unset/zero
  ivar arriving from C maps to `null` (never UB). Unregistration is explicit (e.g., on `dealloc`).
- **R2 — `p.value` read/write through `@cLayout` `T*` inside `unsafe`:**
  Allow `p.value` (read) and `p.value = v` (write) for non-null `T*` pointers to `@cLayout` structs
  and primitives strictly inside `unsafe { ... }` blocks (owner 2026-12-12).
- **R3 — `@exportC` panic containment:**
  Every `@exportC` function body is wrapped in a C-ABI panic barrier: a Bayān panic inside an
  exported callback logs a diagnostic and aborts cleanly (or invokes a registered boundary handler)
  rather than unwinding across foreign stack frames.
- **R4 — C function-pointer type (`extern "C" fn(...) -> R`, Q1379):**
  Introduce a first-class, non-capturing C function-pointer type valid in `@cLayout` struct fields,
  `extern c` parameters/returns, and `@exportC` addresses, enabling COM/UIA vtables and C callback
  registration without manual C shims.
- **R5 — Native run-loop wake hook (Spec 027 Phase 2):**
  Expose a runtime wake hook (`byn_loop_set_wake_cb`) so the Bayān fiber scheduler wakes the host OS
  UI loop (`CFRunLoopSourceSignal` / `PostMessageW` / `eventfd`) whenever a fiber or `.compute`
  result becomes ready, and provides a non-blocking `runReady()` step callable from the UI loop.
- **R6 — Cooperative `.compute` cancellation & `uses blocks`:**
  - Pass a lightweight atomic `CancelToken` (or `Task.isCancelled()`) into `.compute` jobs so
    cancelled work exits cleanly at checkpoints.
  - Introduce an optional `@blocks` annotation on `extern c` declarations (and `uses blocks` effect)
    so UI-thread code gets a compile-time diagnostic if it calls a blocking C function directly
    instead of offloading to `.compute`.

## Acceptance Criteria

1. Lawh's macOS `drawRect:` callback redraws smoothly during live window resize via `Registry<Window>`
   and `@exportC`, with 0 leaks under macOS `leaks` and Fil-C/LSan on Linux.
2. A Bayān panic triggered inside an `@exportC` callback never unwinds into C caller frames.
3. A `@cLayout` struct containing C function-pointer fields compiles and invokes a C vtable in a
   `run/` golden test on Linux, macOS, and Windows.
4. A `.compute` job checking `CancelToken.isCancelled()` exits within 10 ms of scope cancellation.
