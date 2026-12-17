# 038 — Tasks
Plan: ./038-plan.md
Status: draft
Release: unscheduled (proposed 0.5.7 for R1–R4, 0.5.8 for R5–R6)
Sources: `./038-plan.md`; `./038-spec.md`

- [x] T1 `std.ffi.Registry<T>` generational handle registry — files: `lib/std/ffi/registry.byn`,
  `lib/std/ffi/registry.test.byn`, `src/semantics/stdsource.byn`, `tests/cases/run/ffi-registry.byn` —
  covers: R1 — done when: insert/update/withValue/remove/stale-handle/zero-handle tests pass,
  `std-source.test.sh` and `std-naming-lints.test.sh` pass, and the `run/` golden case passes.
- [ ] T2 `p.value` read/write through `@cLayout` `T*` inside `unsafe` — files: `src/semantics/`,
  `src/emitter/cprint/`, `tests/cases/run/`, `tests/cases/diag/` — covers: R2 — done when: read and
  write work inside `unsafe`, outside `unsafe` emits a diagnostic, and both golden cases pass.
- [ ] T3 `@exportC` C-ABI panic barrier — files: `src/emitter/cprint/program.byn`,
  `src/driver/runtime.byn`, `tests/cases/run/` — covers: R3 — done when: a panic inside an
  `@exportC` callback logs and aborts cleanly without unwinding across C caller frames.
- [ ] T4 C function-pointer type (`extern "C" fn(...) -> R`, Q1379) — files: `src/parser/`,
  `src/semantics/`, `src/emitter/`, `tests/cases/run/`, `tests/cases/diag/` — covers: R4 — done
  when: `@cLayout` structs with C function-pointer fields compile and invoke a C vtable in a `run/`
  golden test on Linux, macOS, and Windows.
- [ ] T5 Native run-loop wake hook (`byn_loop_set_wake_cb` + `runReady()`) — files:
  `src/driver/runtime.byn`, `tests/cases/run/` — covers: R5 — done when: a fiber/compute wake
  invokes the registered C callback and `runReady()` drains ready work without blocking.
- [ ] T6 Cooperative `.compute` cancellation (`Task.isCancelled()`) and `@blocks` / `uses blocks` —
  files: `src/semantics/`, `src/driver/runtime.byn`, `tests/cases/run/`, `tests/cases/diag/` —
  covers: R6 — done when: a cancelled `.compute` job exits within 10 ms at a checkpoint and calling
  an `@blocks` extern without `uses blocks` emits a compile-time diagnostic.
