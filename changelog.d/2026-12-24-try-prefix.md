section: Changed
- `try` is a prefix operator over the call after it and what is chained to that call (spec §8, approved in revision 0028):
  - `try f() + 1`, `try f() + try g()`, `assert try f() == 42` and `try f() ?? 0` compile without parentheses. Code that has them compiles as before.
  - A failing call in the middle of a chain is handled: `try load().port`.
  - BYN1054 now means "`try` on an operand that cannot fail", such as `try !f()` or `try (f() + 1)`. Its fix moves `try` to the call that fails.
