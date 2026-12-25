# File system in std (2026-12-24)

Asked by Dalil, Lawh and Midad. Design: `docs/design/2026-12-24-std-file-system.md`. Runtime version 39.

- `Fs.rename(replacing: false)` (Q1423). An option with a default is a second builtin under its own key, picked by the option's name (`t9NamedForm`), so existing calls emit the same C.
- `Io.create(replacing: false)` and `Fs.syncDirectory` (Q1424).
- `Fs.entries` reads in bulk on macOS (Q1425). `runtime/tests/fs-entries-bulk.c` compares both roads; mount points and firmlinks differ in the bulk answer and keep their own `fstatat`.
- `Fs.info`, `FileInfo`, `FileKind`, `Fs.readLink`, `Fs.symlink` (Q1426). `t9DirEntry` and `t9FileInfo` share `t9Struct`.
- Extended attributes: get, set, list, remove (Q1427).
- `Fs.clone` on APFS (Q1428).
- Tested on macOS only. The runtime compiles for `x86_64-windows-gnu`, `x86_64-linux-gnu` and `x86_64-linux-musl`; nothing ran there.
