## 2026-12-24: moving between tasks takes the storage

- `send(move xs)`, a compute child's `move` argument and a task's result hand over list and map buffers that live in the general heap (`t68Move`, `t246MoveToGeneral`); a channel slot holds the item itself, with no arena. Texts are still copied: by `send`, and again by a `receive()` in a child. Design, soundness and figures: `docs/design/2026-12-24-moving-between-tasks.md`.
- Released now, leaked before: a sent list's original, items left in a dropped channel with the `Sender`s in them, a value whose `send` failed or was canceled, a compute result nobody joined (`byn_task.drop`).
- `take()` and `removeLast()` in a lock give a value that may leave the guard (`region.byn`). `trySend` locks the channel (`byn_channel_try_room`, runtime 40).
- Found, not fixed: in debug builds the ownership checker's table (`byn_own_table`) has no lock, so two compute children that own lists can crash it (ThreadSanitizer: `byn_own_insert`; seen before this change too).
