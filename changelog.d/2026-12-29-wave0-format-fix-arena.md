section: Fixed

- Reduced `bayan format` peak RSS by scoping `restyle` operator probes, `layout` rounds/checks, and `packageNames` scans in `Arena`s (`src/semantics/types.byn` alone: 247.8 MB -> 19.8 MB; in `src/`: 414.3 MB -> 71.7 MB), and wrapped `bayan fix` per-file and per-root processing in `Arena`s.
