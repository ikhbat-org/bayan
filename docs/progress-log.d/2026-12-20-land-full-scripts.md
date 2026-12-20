## 2026-12-20: full landings run the script tests

Train 65..66 changed a `lib/std` test and landed with `src/semantics/stdsource.byn` stale: full-scope landings ran golden and leak shapes only. They now also run `suite --only scripts` (which includes the docs check). Bayan `test` blocks still run only in CI and full suites.
