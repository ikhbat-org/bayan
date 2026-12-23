section: Fixed

- `if let ys = f()` and `while let ys = f()` release the value when `f` returns an optional that owns storage (`List<T>?`, `Map<K, V>?`, a struct holding one): at the end of the `if`, or of each pass of the loop, however it is left. It leaked before (Q1417).
- Releasing a deeply nested value no longer overflows the stack when its type holds itself through a `List`, a `Map` or an `Owned<T>` box: a chain of 300,000 nodes is released in bounded stack (Q1413).
- `Owned(move x)` and `Untrusted(move x)` take their type from `x`. Without an expected type, or with an optional one (`next: Owned(move top)`), the compiler stopped with "cannot lower BoundErrorExpr".
- A list that a call returns is released when only its `.span` is read: `total(makeList(16).span)`, `let w = makeList(16).span`.
- Compiling a `std.regex` pattern that ignores case no longer leaks the strings of its case mappings.
- A box made by `Owned(…)` that nothing keeps (an argument, a member read) is released with its statement; it leaked before.
