section: Changed
- The landing queue retries transient failures (git locks, network, a host short of memory), lands docs-and-scripts-only branches without golden, runs leak shapes on a second host while golden runs, and lands two or more pending entries as one merge train (`LANDQ_TRAIN=1`, default; one by one when the train fails); design `docs/design/2026-12-19-faster-landings.md`.
