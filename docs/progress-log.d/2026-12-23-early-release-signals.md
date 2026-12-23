## 2026-12-23: early release of borrowed values, and macOS signal masks (0.5.9)

Both came from Midad (handoffs `midad-bayan-2026-12-19` and `-23`). `ldHoldFile` judged ownership from the lowered value, where a spill
or a conversion of a place looks like a fresh value. It now takes the bound operand: one that reads a place (`ldNamed`, through
`t24IsPlace`) is never held, and neither is one whose call is held already under a conversion (`l.heldExprs`). A probe of the forms found
map entries and optional wraps crashing too, with no second argument needed. Case: `run/file-holder-place-argument`.
The runtime now uses `pthread_sigmask` everywhere. Case: `run/child-directory-worker-signals`, which hangs on the 0.5.8 runtime on macOS.
Left open: a mixed operand (`place ?? fresh`) does not close its fresh side (`work/todo.md`).
