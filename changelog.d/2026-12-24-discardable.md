section: Added

- `@discardable` on a builder method lets a caller leave out its result: `ui.label(text, to: row)` needs no `let _ =`. It is only for a `ref this` method that cannot fail and returns a struct of plain values, such as an id (decision 035).
