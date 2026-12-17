## 2026-12-23: `test --mutate` skips std and dependencies; `std.regex` case folding leaks nothing

- `mutateTests` passes the files of `<std>/` modules and dependency packages as skipped (`schemaSiteOf` and `schemaFinish` split out of `buildSchema`).
- `std.regex`'s `addCases` builds its case-mapping strings in an arena freed on return.
