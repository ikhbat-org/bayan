# File system in std (2026-12-24)

Asked by Dalil, Lawh and Midad. Design: `docs/design/2026-12-24-std-file-system.md`. Runtime version 39.

- `Fs.rename(replacing: false)` (Q1423). An option with a default is a second builtin under its own key, picked by the option's name (`t9NamedForm`), so existing calls emit the same C.
- `Io.create(replacing: false)` and `Fs.syncDirectory` (Q1424).
