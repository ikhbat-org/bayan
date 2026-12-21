## 2026-12-22: release cut requires green release-only gates on dev

The 0.5.8 release PR failed `release.yml`'s `leak-check` (full LSan) and `ddc/reexport`: gates that run only on
PRs into `main`, tags and dry runs, so they never ran on `dev` before the cut. `ship.sh gates` now dispatches them on
`dev`, and `ship.sh cut` (step `release-gates`) refuses unless a green `release.yml` dry run and a green `ci.yml` run
exist for dev's exact commit.
