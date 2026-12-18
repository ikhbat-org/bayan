section: Fixed
- `ship.sh dry-run` runs the pull request's range checks (`golden-commit-check.sh`, `bootstrap-fresh.sh` over `main..release/<v>`) before it pushes, so a range the PR would refuse is caught locally.
