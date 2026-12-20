## 2026-12-21: leak plan task 4, steps 1 to 3

Three Neon steps landed as train 102..103: one predicate for fresh builtin results, owners for fresh composite temporaries, and builtin arguments released by default with a denylist of storing builtins. New cases `run/leak-shape-fresh-builtins`, `run/leak-shape-composites` and `run/leak-shape-builtin-args`, ASan and LSan clean on bayan-test01. Found on the way: a `Map<string, _>` keeps its keys as views, so a computed key leaks its buffer (Q1400, 0.6). Step 4 (region summaries) is proposed for 0.5.9. wp1 was unreachable from 01:08 to 05:22.
