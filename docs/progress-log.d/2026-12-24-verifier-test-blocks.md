## 2026-12-24: the ownership verifier over test blocks (Q1415)

`bayan test` honors `BAYAN_VERIFY_OWNERSHIP=1` (`src/driver/test.byn`). Over the test blocks of `src/`, `lib/std/` and `tools/*.byn` it found 23 sites of five shapes. Four were real leaks and are fixed in `src/emitter/lowerdrop.byn` and `lowerexpr.byn` (`ldMarkIterable`, `ldMarkTemporary`, `ldMarkBoundCall`, `ldMarkBuiltinArguments`); the fifth, a list literal as a `catch` handler's value, was a gap in the verifier. One site in `golden.byn` binds its list first.
