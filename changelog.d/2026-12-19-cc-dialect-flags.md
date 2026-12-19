section: Changed
- `bayan cc` without `--mode` now adds the C dialect flags `bayan build` uses (`-std=c11 -fwrapv -ffp-contract=off`) after the target flags, but not `-w` or any optimization flag (Q1408).
