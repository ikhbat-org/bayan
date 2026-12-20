## 2026-12-20 — plan 058 task 5: release non-`dyn` `Owned<T>` boxes

- Verified that `Owned<T>.value` borrows are already tracked by the region checker (`region2.byn` `argPath`/`t41Roots`, `ownership.byn` `t24IsPlace`, read-only in `calls4.byn`), so releasing a non-`dyn` `Owned<T>` with its owner is safe.
- Included all `.owned` types in `ltree.dropsHandle` (and thus `ltree.ownsHeap`), updated `cprint/channel.byn` to clear non-`dyn` `Owned<T>` locals with `= NULL` and emit `bynh_own_drop_<key>` (releasing payload via `ldReleaseHelper` if `ownsHeap`, then freeing the box with `byn_owned_release`).
- Added `tests/cases/run/leak-shape-owned-box.byn` + `.stdout`, and updated `lowerdrop.byn`, `cprint/drop.byn`, `docs/bayan-questions.md` (Q1329 (6b)) and `docs/memory-leaks.md`.
