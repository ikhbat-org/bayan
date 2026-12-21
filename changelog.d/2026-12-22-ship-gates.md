section: Changed
- `ship.sh gates <X.Y.Z>` dispatches the release-only CI gates (`release.yml` dry run, `ci.yml`) on `dev`, and `ship.sh cut` refuses unless both already ran green on dev's exact commit.
