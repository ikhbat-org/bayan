section: Fixed
- `ship.sh cut` commits the release as three commits (release, expected output, bootstrap), like `next-dev`; the single commit was refused by the pre-commit hook (spec 019 R14) after a passing preflight.
