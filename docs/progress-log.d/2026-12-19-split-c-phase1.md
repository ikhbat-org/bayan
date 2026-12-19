## 2026-12-19 — `--split-c` phase 1 (0.5.8, decision 032)

- Per-module C units (`cprint/program.byn` `t6SplitUnits`), the `objects/` cache and link (`cache.byn` `t9CompileSplit`),
  zig trim and eviction covering units; cli case `ASplitBuildRecompilesOneUnit-split{,-2,-3}` (6 units cold, 1 compiled and
  5 reused after a body edit in one module). Literals, file names and error codes keep their global numbering (content
  naming left for phase 2). Measurements in the design.
