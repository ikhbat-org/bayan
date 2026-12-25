section: Changed
- In `std.regex`, `\s` and `\S` now cover every Unicode `White_Space` rune (the vertical tab, U+00A0 and U+3000 included), as `\w`, `\d` and `\b` already cover all scripts (Q1391).
