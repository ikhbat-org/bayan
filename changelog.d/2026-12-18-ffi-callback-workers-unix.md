section: Fixed
- The golden case `run/ffi-callback-workers` runs on Unix only (`// os: unix`), like the other compute-worker cases: Windows has no worker threads beyond worker 0 yet (spec 027 phase 2), so it panicked there before reaching the registry.
