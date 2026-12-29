# 2026-12-29: Wave 3.3a stdlib polish (`Set<T>`, `assertPanics`, `Io.append`, same-file `Fs.rename`)

On `feat/wave3-stdlib-polish`:
- Added `std.collections` (`lib/std/collections/set.byn`, `Set<T> where T : struct`) with `empty`, `create(from:)`, `length`, `isEmpty`, `hasItems`, `contains`, `containsAll`, `containsAny`, `equals`, `add`, `addAll`, `remove`, `clear`, `merge`/`merged`, `filter`/`filtered`, `subtract`/`subtracted`, `elements`, `copy`, and `copy(to: arena)`.
- Added `assertPanics(body)` / `assertPanics(body, with: text)` (also `Test.assertPanics`), backed by `byn_panic_catch` in `runtime/bayan-rt.c` (fiber-state-aware, running inner `defer panicking` handlers).
- Added `File Io.append(string path)` (Q1390): POSIX `O_RDWR | O_CREAT | O_APPEND | O_CLOEXEC` with `write()`, Windows `OPEN_ALWAYS` with atomic EOF `OVERLAPPED` writes (`0xFFFFFFFF`/`0xFFFFFFFF`).
- Made same-file and same-directory `Fs.rename` succeed across macOS, Linux, and Windows under both `replacing: false` and `replacing: true` (Q1423), while still rejecting distinct hard links with `replacing: false`.
- Added unit tests (`lib/std/collections/set.test.byn`), 4 `tests/cases/run/` cases, updated `tests/cases/emit/run-c.sha256` and `tests/cases/FREEZE.tsv`, and regenerated `src/semantics/stdsource.byn`, `src/driver/runtime.byn`, and `bootstrap/`.
