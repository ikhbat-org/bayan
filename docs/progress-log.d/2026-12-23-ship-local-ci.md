## 2026-12-23: `ship.sh` accepts local macOS golden shards

CI run 51069350054 for 0.5.8 lost macOS golden shards to GitHub's macOS capacity through six attempts, and no job failed. The owner
asked for `ship.sh` to accept a GitHub or a local result. `local-ci <run-id>` runs only the shards GitHub canceled without a runner,
on the tested commit with that run's compiler, and records each pass with the run, tree and log hash. `cut` and `merge-release`
check the record; every other non-green job, and `release.yml`, still refuses. `scripts/release/ship.test.sh` covers the refusals.
