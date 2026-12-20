## 2026-12-20 — plan 058 task 5, item 6: error-value payload release (spec 036 R3)

### Step 1: Shape map (released vs. leaking)

| Shape | Status before | Status after | Example |
|---|---|---|---|
| `catch` with binding, read-only | Released (`ldCatchReleases` / `.releaseCaught`) | Released | `f(n) catch (e) { e == Bad.plain ? 0 : 1 }` |
| `catch` rethrow `fail e` | Released at final handler (`.releaseCaught` skipped on failure exit) | Released | `f(n) catch switch { .held e => { fail e } }` |
| Multi-frame `try` propagation to final `catch` | Released at final handler (`lowerPropagate` hands error up) | Released | `i64 g(i64 n) fails Bad => try f(n)` then `g(n) catch 3` |
| `catch` discarding (`f() catch default`) | Released (`owner = r.error`, `.releaseCaught`) | Released | `f(n) catch 0` |
| Fresh read-only error local (`let e = Bad.held(...)` / `makeErr(n)`, switched / compared / reassigned / returned / `fail e`) | **Leaked** (`ldReleases` only checked `Result` locals) | **Released** (`ldScanResults` + `ldFreshError` + `ldErrorReadOnly` + `ldHandOver` on `failStmt`) | `let e = Bad.held(make(n)); e switch { .held(let xs) => xs.length, _ => 0 }` |
| Temporary error call result (`makeErr(n) == Bad.plain`) | **Leaked** (`ldTempOwns` excluded error types) | **Released** (`ldTempOwns` includes `ltree.resultErrorOwns`) | `t += makeErr(1000) == Bad.plain ? 0 : 1` |
| Non-fresh or copied error local (`let e = r.err`, `let e2 = e`, `takeErr(e)`) | **Leaked** | **Still leaks** (copyable error values share payload; releasing risks double free) | `let e = r.err; let e2 = e` |
| `Result` (error-only owning) in struct field / list | **Leaked** | **Still leaks** (`Result<i64, Bad>` is copyable, so aggregates holding it are copyable) | `struct Holder { Result<i64, Bad> r }` |
| `Result` (error-only owning) local passed to function | **Leaked** (temporaries `code(refuse(n))` are released) | **Still leaks** (callee may copy/store `r`) | `let r = refuse(n); code(r)` |

### Step 2: Changes

- `src/emitter/lowerdrop.byn`: extended `ldTempOwns`, `ldReleases`, `ldBeforeAssign`, and `ldScanResults` (`ldFreshError`, `ldErrorReadOnly`) to release fresh, read-only error locals and temporary error call results while keeping any copied/non-fresh shape untouched.
- `src/emitter/lowerstmt.byn`: added `ldHandOver` in `.failStmt` so a registered error local passed to `fail e` is cleared before cleanups run.
- Added `tests/cases/run/leak-shape-error-payloads.byn` (+ `.stdout`), updated `docs/memory-leaks.md` Known gaps, and added `changelog.d/2026-12-20-error-payloads.md`.
