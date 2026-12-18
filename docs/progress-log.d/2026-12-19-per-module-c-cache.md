## 2026-12-19 — design: per-module C emission and `.o` cache (0.5.8, decision 032)

- `docs/design/2026-12-19-per-module-c-cache.md`: units per module with a shared `bayan-prog.h`, helpers/data/main in their
  own TUs, content-named literals/files/error codes so a module's C depends only on it, object key and `objects/` cache under
  the shared LRU cap, risks (inlining, `-g` paths, Windows), measurement plan, opt-in `--split-c` default off. Q1410 open;
  not yet built.
