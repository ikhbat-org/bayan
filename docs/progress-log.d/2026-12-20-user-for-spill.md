## 2026-12-20: release spilled user-iterator iterable (plan 058 task 5)

`lowerUserFor` now registers both the binder's enumerator spill local (`user.spill`) and the rvalue spill temporary (`spill(...)`) with `ldHoldSpill` when `l.tempsOn` is active and the type owns storage (`ldOwnsHeap`, excluding generator frames), so `ldEndTemporaries` and scope cleanups release it exactly once on every exit path. Added `tests/cases/run/leak-shape-user-for.byn`.
