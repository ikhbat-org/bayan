# `e.name` on an error value (2026-12-24)

- A new `BuiltinMember.errorName` on error sets and error unions reads the static table `byn_error_names` by the error's code; the table is emitted only when a program uses it. The text is static for the region checks, and reading it keeps no copy of the error. Asked by Dalil on 2026-12-20.
- `switch` on a caught error as an expression already works: `OpError e => e switch { … }` and `let e => e switch { … }`.
- Found, not fixed: a composed set's own name as the arm (`AnyError e =>` with `union error AnyError = A, B`) is refused with "`A | B` cannot match `A | B`"; `let e =>` is the way today. `.name` on a plain union is in spec §3.12 and not built (Q1434).
