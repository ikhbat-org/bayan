section: Changed
- `Io.stdin.readAll()` and `Io.stdin.readAllBytes()` now return untrusted values, as `readLine` does: clear the mark with `.trustUnchecked() because "…"` after checking them. `Untrusted(x)` of an already untrusted `x` is now `x` (Q60).
