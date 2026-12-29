section: Added

- `std.collections` (`import std.collections`): `Set<T>` (`where T : struct`), an insertion-ordered set of unique keys with `empty`, `create(from:)`, `add`, `addAll`, `remove`, `clear`, `contains`, `containsAll`, `containsAny`, `equals`, `merge`/`merged`, `filter`/`filtered`, `subtract`/`subtracted`, `elements`, `copy`, and `copy(to: arena)`.
- `assertPanics(() -> void body)` and `assertPanics(() -> void body, with: string text)` (also spelled `Test.assertPanics`): runs `body` and verifies that it panics (and optionally that the panic message contains `text`), after running inner `defer panicking` handlers.
- `File Io.append(string path)` (Q1390): opens or creates a file for appending without truncating existing contents, with atomic end-of-file writes (`O_APPEND` on POSIX, `OVERLAPPED` `0xFFFFFFFF`/`0xFFFFFFFF` on Windows).
- `Fs.rename(path, to: target, replacing: false)` (and `replacing: true`) now succeeds everywhere when `path` and `target` name the same file or directory entry, including case-only renames on case-insensitive file systems (Q1423).
