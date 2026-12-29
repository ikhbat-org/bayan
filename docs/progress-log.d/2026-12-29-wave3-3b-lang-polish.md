# 2026-12-29: Wave 3.3b language polish (Q1280, Q1377, Q1376, Q1333)

On `feat/wave3-lang-polish`:
- Allowed trailing commas before `)` in parameter lists (`src/parser/decls.byn` `parseParamsWith`, Q1280), while keeping leading/double commas as BYN1110.
- Made unsuffixed whole-number literals adopt `dec` from their context (`let dec x = 0`, `price * 3`, `3 * price`, `cond ? 0 : price`, `dec?`, `switch`, Q1377) in `src/semantics/express.byn` and `src/semantics/express3.byn`, keeping typed constants, suffixed literals, floats, and out-of-range whole numbers rejected.
- Changed `dec(x)` on a runtime float (or suffixed float literal) to emit BYN2304 help text naming `dec.fromF64(x, digits: n)` with no fix-it (`src/semantics/express3.byn` `t21BindConversion`, Q1376), while keeping the `0.1dec` fix-it for unsuffixed float literals.
- Extended `I.saturatingFrom(x)` to accept integer operands in addition to floats (Q1333): updated `src/semantics/calls.byn`, `src/semantics/fold.byn` (+ `src/semantics/fold-t29.test.byn`), `src/emitter/cprint/builtin.byn`, and added `byn_sat_<T>_i`/`byn_sat_<T>_u` helpers in `runtime/bayan-rt.h`.
- Added 3 `tests/cases/run/` cases and 2 `tests/cases/diag/` cases, updated 4 affected `diag/` expected files, `tests/cases/emit/run-c.sha256`, `tests/cases/FREEZE.tsv`, `src/driver/runtime.byn`, and regenerated `bootstrap/`.
