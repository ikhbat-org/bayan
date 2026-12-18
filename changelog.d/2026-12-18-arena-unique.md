section: Fixed
- A plain `let a = Arena()` is freed when its block ends (it leaked its slabs; Lawh leak #1). `Arena` is now `unique` (spec 036 R2, Q1317): `let b = a` is BYN2780 (write `move a`, or pass it by `ref`), a moved arena is freed once by its new owner, and a returned one by the caller.
