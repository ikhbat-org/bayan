# 2026-12-24: borrows of `if let` values, and `catch` with a place as fallback

- Findings 1, 2 and part of 7 of the adversarial memory-safety review.
- `letHoldsValue` and `partOfNewValue` (`src/semantics/region.byn`): the let-binding of a new value is declared one level deeper. A binding of what a place holds keeps its depth, so views of it still compile. `declareHeld` (`region2.byn`) does the same for `spawn` arguments, `switch` arms and `for` items.
- `ldOwnedPart` (`src/emitter/lowerdrop.byn`): when the other side of `catch` or `??` may read a place, a second local holds the call's value and is the one released.
- Left open: a view taken from a `switch` on a new list leaks the list; `if let a = n switch { … make() }`, `[make(1), make(2)][1].span`, an assignment from `(a() ?? b()).span`, and a loop over a literal of new lists whose items a task borrows still leak and trip the verifier.
