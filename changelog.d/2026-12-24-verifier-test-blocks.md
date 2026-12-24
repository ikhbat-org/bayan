section: Fixed
- Four kinds of unnamed value no longer leak: the lists in `for xs in [make(1), make(2)]`, the value of `f() ?? v` read for a field, the list behind `let w = words()[3]`, and a list passed to `Hex.encode` or `Io.run` (Q1415).
