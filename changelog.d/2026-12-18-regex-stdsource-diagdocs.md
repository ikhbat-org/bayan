section: Fixed
- `std.regex` builds again: the ASCII letter test in `addCases` compared a `u32` with rune literals (BYN2208), and the embedded std source (`src/semantics/stdsource.byn`) now carries the regex changes since 36e581f334; the `(?:)(?i)a` refusal offset in its test is 4.
- The `BYN2876` and `BYN2909` explanation examples report only their own code.
