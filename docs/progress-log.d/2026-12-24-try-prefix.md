# `try` as a prefix operator (2026-12-24)

- `parsePrefixed` parses the operand of `try` as a prefix expression plus a trailing `with { … }`, instead of everything down to `??`.
- `collectTrySteps` lists the calls and literals a chain goes through; `bindTryStep` wraps each failing one in its own `BTry`, as `(try a()).b()` would. The bound tree has no new node, so lowering is unchanged.
- `try f() catch g()` is still an error (Q1314 stays open).
