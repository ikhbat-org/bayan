section: Added

- `scripts/release/ship.sh local-ci <run-id>` runs, on an Apple silicon Mac, the macOS golden shards that GitHub canceled for lack of a runner; `cut` and `merge-release` accept those recorded passes in place of the missing jobs, and nothing else.
