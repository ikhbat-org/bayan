Bayān 0.6.0 introduces the owned `Text` type alongside borrowed `string` views (Spec 033), providing deterministic scope-exit and reassignment frees with zero regressions on existing `string` code.

### Highlights
- **Owned `Text` type (Spec 033):** New `Text` built-in type (`Text("…")` or `"…".copy()` when `Text` is expected) that follows §9.3 unique ownership and frees its buffer deterministically on scope exit, reassignment, and container/struct drop — verified leak-free (0 bytes leaked across 52 LSan leak-shape cases and 1,000,000-reassignment memory bound).
- **Zero-copy `Text` → `string` borrowing:** A `Text` value is accepted anywhere a `string` is expected as a region-checked borrow with full read parity (`length`, `runes`, `bytes`, `lines`, slicing, `==`/`!=`/`<`/`<=`/`>`/`>=`, interpolation, and `string` methods) and no extra allocation.
- **New diagnostics (`BYN2308`, `BYN3308`):** `BYN2308` flags storing a borrowed `string` where `Text` is required with a `.copy()` fix-it; `BYN3308` rejects holding a `string` view of a temporary `Text` dropped at statement end.

### Before you upgrade
Nothing. Existing `string` code continues to compile and run unchanged; `std.text.Text` takes precedence when `import std.text` is in scope (use `core.Text` for the owned type in those modules).

### Known limits
Existing `string`-returning producers (`lowercased()`, `replaced()`, interpolation `$"…"`, etc.) remain `string` in 0.6.0 to preserve compatibility; computed `Map<string, _>` key frees (`Q1400`) and `StrBuf` backing frees (`Q1380`) follow in 0.6.1.
