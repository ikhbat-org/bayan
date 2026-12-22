## 2026-12-22: harden `ldFnMayEscapeBorrow` against view escapes (G3)

Hardened `ldFnMayEscapeBorrow` in `src/emitter/lowerdrop.byn` with a single body walk (`ldBodyMayEscapeBorrow`) so kept `for`-iterable, `switch`, and list-query operands are not released at block end when a borrowed `string` view could escape through a module-level variable assignment or mutation, a lambda/closure capture, a `move` expression, a `spawn` or `scope` construct, or a storing/extern call (`semantics.callMayStore`). Added golden test `tests/cases/run/iter-view-escape-kept.byn`.
