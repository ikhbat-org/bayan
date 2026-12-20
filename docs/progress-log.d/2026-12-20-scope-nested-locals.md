## 2026-12-20: release locals of blocks nested in a `scope` body (plan 058 task 5)

`checkSpawnBorrows` already refuses borrowing any local declared in a block nested inside a `scope` body (BYN3002) and refuses assigning over any local borrowed by a task (BYN3004). Removed the `l.fiberScopes.length > 0` nested-block skip in `ldNoteDrop` and the assignment skip in `ldBeforeAssign` so `ownsHeap` locals of nested blocks inside `scope` bodies are released at their block exit on every path (and cleared on `move` into `spawn` via `ldLowerMove`). Added `run/leak-shape-scope-nested-locals`.
