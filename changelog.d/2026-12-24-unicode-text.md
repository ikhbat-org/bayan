section: Added

- `import std.text` has Unicode text operations that depend on no language or machine (Unicode 16.0.0): `Text.uppercased`, `lowercased` and `titlecased` with the full mappings (`ß` gives `SS`, a final `Σ` gives `ς`), `Text.caseFolded` and `Text.equalsCaseless(a, to: b)`, `Text.normalized(s, as: .nfc)` or `.nfd` and `Text.isNormalized`, `Text.graphemes(s)` for the characters a reader sees, and the simple case mappings of one `rune`. Text with nothing to change is returned without a copy, by all but `titlecased`.
