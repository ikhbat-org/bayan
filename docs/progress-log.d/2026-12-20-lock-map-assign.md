## 2026-12-20 — plan 058 task 5: lock content map/element overwrite release

- Allowed `ldStablePlace` (`src/emitter/lowerdrop.byn`) for `.guardValue` and `.mapIndexSet` inside a lock's content so `ldBeforeAssign` releases the old value for `g.value[k] = v`, `g.value[i] = v`, and `g.value.f = v` before storing the replacement (no-op when a missing map key inserts `{0}`).
- Updated `ldReleaseStatement` (`src/emitter/cprint/drop.byn`) to use `t291ReleaseHelper` when releasing a place inside a lock's content (`t246InShared`), so strings relocated into `byn_general` are also freed.
- Added `tests/cases/run/leak-shape-lock-map-assign.byn` and `.stdout`, updated `src/emitter/lowerdrop.byn` header comment, and added `changelog.d/2026-12-20-lock-map-assign.md`.
