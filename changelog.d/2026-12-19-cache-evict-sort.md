section: Changed
- The build cache orders entries for eviction with a stable merge sort (O(N log N)) instead of an insertion sort, so trimming a cache of tens of thousands of entries stays fast (design `docs/design/2026-12-19-per-module-c-cache.md`, Neon's finding 7).
