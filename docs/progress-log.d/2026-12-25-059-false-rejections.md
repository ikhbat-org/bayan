## 2026-12-25: 0.5.9 false rejections

- Two tasks that read `h`, then `h.xs.mutableSpan()` after the `scope`, are legal again. `Regions.mutations` holds plain
  uses since Q1320; `checkSpawnBorrows` counted them as writes. A writable view taken while a task still reads the place
  is BYN3004 (0.5.8 accepted it).
- A change in one arm of an `if` or `switch` no longer ends a borrow for a sibling arm (`usesAfter`, `region2.byn`).
- New rejection, a use-after-free before: the viewed place changes while a task still reads the pattern binding.
- `n = t.join()` and `n += t.join()` end the task's borrows, as `let n = t.join()` does; `n ??= t.join()` does not.
- `Hex {}` and the other built-in namespace structs are BYN2836.
- The five `narrowing-*dyn-ref*` cases already match: their expected files were updated in 21823b50b5 (cause 351519a97f).
- The 79 reviewed campaign programs have no other false rejection than the two-task shape.
- Not done: the `switch` leaks of Q1401 (`(move x) switch`, a new subject with a non-plain result); they stay in the 0.6
  row of plan 061. A `List<string>` in an optional struct field also leaks its strings, in 0.5.8 too.
