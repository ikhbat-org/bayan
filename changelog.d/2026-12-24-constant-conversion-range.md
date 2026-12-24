section: Changed
- Converting a constant that does not fit to an integer type is now a compile-time error (BYN2203) instead of a panic on every run: `u8(300.0)`, `u8(-1.0)`, `i32(1.0 / 0.0)`, and also `u8(200 + 100)` or a constant's name (Q1332).
