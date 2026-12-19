## 2026-12-19 — `bayan cc` dialect flags (Q1408, Q1409)

- Owner picked Q1408 (b): `ccDialectFlags` splits the build's target and dialect flags from `-w` and the mode's optimization flags; `bayan cc` without `--mode` adds the dialect flags. Q1409 kept: `.byn` inputs go to the C compiler unchanged until phase B.
