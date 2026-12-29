section: Added

- Trailing commas are now accepted before `)` in parameter lists (`void book(i64 room, i64 nights,)`, Q1280).
- Unsuffixed whole-number literals now adopt `dec` from their context (`let dec total = 0`, `price * 3`, `3 * price`, Q1377).
- `I.saturatingFrom(x)` on integer types now accepts integer operands as well as floats, clamping to `I`'s bounds at compile time and run time (Q1333).
- `dec(x)` on a runtime float (or suffixed float literal) now reports BYN2304 with help text naming `dec.fromF64(x, digits: n)` and no placeholder fix-it; unsuffixed float literals keep their `0.1dec` fix-it (Q1376).
