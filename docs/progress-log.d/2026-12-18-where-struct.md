## 2026-12-18 - `where T : struct`

Parser: `struct` is a bound in `where` (WhereClause.copyable). Semantics: TypeParam.copyable makes t6Find treat T as copyable; checkConstraints reports BYN3226 for a unique argument. Cases: parse/where-struct, diag/where-struct-unique, run/where-struct-copyable.
