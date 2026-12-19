## 2026-12-19 — spec 036 R1: one drop table for runtime handles

- `ltree.dropsHandle` replaces the list in `t81Droppable`; `ltree.ownsHeap` counts every handle it names, and
  `ldReleaseHelper` drops a handle field, element, map value or optional through `t86DropCall` (0.5.8 plan task 3).
  Case `run/leak-shape-handle-containers`: struct `Receiver`, `List`/`Map`/optional `Sender`, `List<Arc>`, `Mutex`
  field. `Task<T>` stays out (its scope frees it); an `Arc<T>` whose `T` is a struct holding handles still does not
  drop them (`t291PayloadDrops`).
