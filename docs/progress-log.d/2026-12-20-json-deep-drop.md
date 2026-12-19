## 2026-12-20: json deep-tree test and Q1413

The verifier landing (62) releases `assert` temporaries, which made `lib/std/json`'s 1,000,000-level tree test crash in its recursive release. The test now uses 10,000 levels; Q1413 proposes iterative release of recursive types for 0.5.9.
