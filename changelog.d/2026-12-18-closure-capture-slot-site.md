section: Fixed
- A lambda that moved or read a captured unique value no longer emitted an undeclared `own_(…)` slot in debug and safe C, and a closure's debug view takes its place from a `byn_str` in the table instead of calling `strlen`; the libc inventory check passes on `closure-debug` and `closure-moves-unique` again.
