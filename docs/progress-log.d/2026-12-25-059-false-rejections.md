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
- After a review: a spawned call holds what each argument views (`Regions.held`, `holdViews`), not only the local it names;
  this closes the use-after-free the arm rule opened for `spawn f(xs.span)` in a loop, and the older ones in 0.5.8.
  Items that own no freed storage (strings) stay free to outlive a `clear()`.
- `checkSpawnBorrows` never saw a `while` or `do` loop, whose span is only its keyword, nor when a `defer` runs. Both fixed.
- A `List` slice has the type `Span`; one that only becomes a `ReadOnlySpan` or is only read no longer counts as a write
  beside a task (`readViews`). The conversion leaves no bound node, so the receiving type decides.
- Not reported, as before: a store of a plain item (`h.xs[0] = 4`) while a task holds only a view of `h.xs`. It frees nothing.
