section: Added

- **Shared per-module `.o` cache in `bayan build`:** `--split-c` builds cache content-hashed per-module object files under `objects/` (managed by `bayan cache stats` and `bayan cache clean`), compiling missed units in parallel and reusing cached module objects across rebuilds and entrypoints.
