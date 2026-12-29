section: Fixed

- Fixed per-message memory leaks in `bayan lsp` by reading, handling, and framing each JSON-RPC message inside a per-message `Arena` and removing dead retained document storage.
