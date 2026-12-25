section: Fixed

- Two tasks that read the same struct no longer count as writing it: `spawn peek(h)` twice, then `h.xs.mutableSpan()` after the `scope`, was BYN3004.
- A change in one arm of an `if` or a `switch` no longer ends a borrow that only a sibling arm uses (spec 9.4 rule 5). A loop that the borrow outlives, or a `defer`, still ends it.
- Constructing a built-in namespace struct (`Hex {}`, `Utf8 {}`, `Fs()`) is BYN2836, as for a declared one; it was "unknown type" or "cannot be called".
- Changing the place an `if let` or `case` binding views while a task still reads the binding is BYN3004; it compiled and could free what the task read.
- A `join()` in an assignment (`n = t.join()`, `n += t.join()`) ends the task's borrows, as one in a `let` does.
