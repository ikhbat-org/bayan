section: Fixed

Enforced workspace file/character budgets in `bayan-lsp` `open()`, capped and evicted `tooLargeKeys`/`tooLargeArena`, and fixed `Workspace` arena teardown/reset ordering; accounted untimed `Io.run` capture buffers against `BAYAN_MAX_MEMORY`; added `Library`/`target`/`out`/`build` skips and file/byte/directory budgets to the driver walk (`bayan format`/`audit`); and capped parser recursion depth with diagnostic `BYN1305` instead of overflowing the stack.
