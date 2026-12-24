### 2026-12-24: `std.text`, Unicode text operations

`import std.text` gives `Text`: full upper, lower and title case, case folding and `equalsCaseless`, NFC and NFD with a quick check, grapheme clusters, and the simple mappings of a `rune`, all from Unicode 16.0.0, the version of the lexer, `std.regex` and the runtime (asked by Dalil and Lawh).

- `tools/unicode/gen-text-tables.byn` writes `lib/std/text/tables.byn` from the files of one Unicode version; `bayan format` on it then gives the committed text. The tables are 106,757 bytes: a property is found in three stages (blocks of 64 code points), a case or normalization record by number.
- `tools/unicode/check-text.byn` runs the module against the official files. All rows passed: UnicodeData.txt 40,116 (the 6 surrogate rows are counted and hold nothing to check), SpecialCasing.txt 119 (16 of them conditional), CaseFolding.txt 1,590, NormalizationTest.txt 19,965 and the 1,094,979 code points its part 1 leaves out, GraphemeBreakTest.txt 1,093. A copy with the private `wordEnd` made public passed the 1,826 of WordBreakTest.txt.
- `checkWords` (BYN5014) skips the standard library, as BYN5104 to BYN5107 do (Q1191): a program that imports `std.text` got eight warnings it could not fix.
- Open: Q1429 (`titlecased` in `std`), Q1430 (a struct, not members of `string`), Q1431 (caseless and normalization), Q1432 (final sigma beside U+0345). `words`, `truncated` and the rest of §16.4's `std.text` are not built.
