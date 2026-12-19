## 2026-12-20 — plan 058 task 3: one drop table, lock and `Arc` payloads

- Most of task 3 landed in 2feeaec148 (`ltree.dropsHandle`, handles walked by `ownsHeap` / `ldReleaseHelper`). The
  gap left was a lock's or an `Arc`'s `T`: `t291PayloadDrops` is now `ltree.ownsHeap`, `byn_arc_drop`'s callback and
  a new `bynh_mutex_free_<T>` / `bynh_amutex_free_<T>` run `ldReleaseHelper` on the `T` (cprint/lock.byn).
- Cases `run/file-container-drop-closes` (File in struct, List, Map value, optional) and `run/arc-mutex-payload-drop`.
- Design and what stays split (`.dropHandle` vs `.releaseLocal` cleanups, `ldHoldsFile`): plan 058 "Task 3 design".
