section: Added
- Added `Text`, an owned, immutable text type (spec 033, first stage). `Text(x)` makes one, as does `s.copy()` where a `Text` is expected. It moves, is freed once when it is assigned over or its owner is dropped, and is accepted wherever a `string` is expected, as a borrow. Operations that return a new `string` are unchanged. In a file that imports `std.text`, `Text` is still that module's struct and `core.Text` is the owned type.
- Added `BYN2308`: a `string` where a `Text` is expected; `bayan fix` appends `.copy()`.
- Added `BYN3308`: a `string` that keeps a view of a `Text` dropped at the end of its statement.
