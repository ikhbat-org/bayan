section: Fixed
- `BYN6206` now names both `out` and `ref` parameters, `byn_scope_cancel_child` drains the calling worker's inbox when canceling a fiber on the same worker (with a `w->canceling` guard against `s->children` UAF), and `bayan build` sets `oneIoWorker` on `#!` script builds.
- `depIsRepoRoot` now uses metadata-only `Fs.info(..., followingLinks: false)` instead of `Io.listDir` on `.git`, and the local golden cache (`golden-v2`, Spec 039 `T6.3`) now caches exported kinds.
- Fixed nightly CI (`result-cache-nightly.yml`, `bench/baseline.sh`, `mutation.yml`), deduplicated `authors.yml` triggers, unblocked `release.yml`'s `docs` job from waiting on non-Linux builds, fixed `interrupt` and `result-canary` test flakes, and added a coverage-drop check to `scripts/selfhost/land.sh`.
