Bayān 0.5.11 is a patch release fixing a `BYN3305` borrow-checker regression on `Callbacks.call`, two high-severity runtime bugs, and whole-compiler `emitter` golden timeouts.

### Highlights
- **Borrow checker (`BYN3305`):** Fixed a false-positive `BYN3305` error when calling `Callbacks.call` / `Callbacks.callShared` with a lambda that captures a plain-value `ReadOnlySpan` and passes it to the callback target without storing it, while preserving escape checks for writable `Span` and borrow-carrying element types such as `ReadOnlySpan<string>`.
- **Runtime hardening:** Fixed panic shield unwinding in `byn_panic_catch` / `byn_panic_resume` (saving and unwinding active shields before `longjmp` and clearing panic state on catch return) and race-free `.compute` idle-worker deadlock detection (`remote_resident` atomic tracking on `byn_worker_set`).
- **Compiler goldens (`T6.4`):** Built whole-compiler `emitter` golden programs with `--mode fast --split-c`, eliminating single-TU `-O2` OOMs under 12 GB while preserving `-O2` runtime speed.

### Before you upgrade
Nothing.

### Known limits
No new limits beyond 0.5.10.
