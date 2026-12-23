section: Changed
- `scripts/release/cut.sh` refuses a release without `changelog.d/summary.md` (highlights, what to do before upgrading, known limits) and puts it above the change list, so the release notes open with it. `ship.sh next-dev` no longer stops at the bootstrap commit when it regenerates on another host.
