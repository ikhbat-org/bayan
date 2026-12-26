## 2026-12-26: spawn targets the emitter cannot lower (BYN6026)

`t56LowerSpawn` panicked on a spawned method, constructor, built-in or function value, and on a `spawn` in a lambda body; a kept built-in call or union case reached the C compiler (BYN4001). `bindSpawn` now reports BYN6026 (BYN6009 for the lambda) in `checkSpawnTarget`. Method spawns, which spec §13.2 mentions, are Q1442.
