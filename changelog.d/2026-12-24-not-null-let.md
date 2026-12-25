section: Added
- **`not null let x` in `switch` arms and nested patterns.** `case not null let guest:` matches a present optional and binds it as a `T`; it also works in a `switch` expression, `Pair { a: not null let x }` and `.booked(not null let guest)`. `case { } x:` is now BYN1093, and `bayan fix` rewrites it (Q1387).
