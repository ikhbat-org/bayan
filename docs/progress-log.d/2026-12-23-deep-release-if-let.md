## 2026-12-23: owned optionals in `if let`, and deep releases (Q1417, Q1413)

- `ldLetValue` finds the value `if let` and `while let` bind; the statement holds it as a temporary. A `while let` opens a scope per pass, so `continue`, `break` and `return` release it.
- `src/emitter/cprint/drop.byn`: the release helper of a type on a cycle is a wrapper around a worker that takes a `byn_rel`. At `BYN_REL_DEPTH` (96) a `List`, `Map` or box is set aside in it; the wrapper releases those afterwards. The state is a local, not a thread-local, because a `drop` can suspend its fiber. A lock or an `Arc` rejects recursive types (BYN6017), so `t291ReleaseHelper` is unchanged.
- Runtime version 37. The macOS signal fix had changed `runtime/` without regenerating `src/driver/runtime.byn`, so the compiler still embedded the old runtime; `scripts/selfhost/gen-driver-files.sh --write` fixed that.
- `Owned(move x)` with no expected type bound to an error expression with no diagnostic; it now infers the type as `Mutex(move x)` does.
- Cases: `run/if-let-owned-optional`, `run/release-deep-values`, `run/owned-move-inferred`; the json test nests 1,000,000 levels again.
- `ldMarkTemporary` looks through `.listAsSpan`, and `ldMarkBoundCall` handles `let w = make().span`: the verifier's `viewOf(makeList(..).span)` gap is closed. Case `run/span-of-fresh-list`.
- `Owned(…)` counts as a fresh value (`ldFreshBuiltin`), so its box is a statement temporary. Found by LeakSanitizer on `run/owned-move-inferred` (80 bytes). Case `run/owned-fresh-argument`.
