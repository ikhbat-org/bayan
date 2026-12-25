# Current

- **T33 — Release 0.5.9** (`work/tasklist.md`): plan in `docs/plans/2026-12-25-061-release-059-roadmap.md`.

## Handoff

- 2026-12-25, stopped at the Claude usage limit (resets 17:20; a resume prompt is scheduled). No workers running.
- Done, on local `dev` (not pushed): roadmap and strategy, breaking changes posted on the board, ownership fuzzer.
- Ready, not merged: `worker/lead-0mdr` (two leaks; reviewed). Needs the bootstrap regenerated to land.
- In progress: `worker/lead-ib3q` (use-after-free): 235 `sem/` cases panic in `t9Module`; resume `lead-ib3q`, see `~/.pi/workers/jobs/lead-ib3q/result-2.md`.
- Next: land both with one regeneration and push; then the 0.5.9 regressions (two-spawn false BYN3004, BYN3008 cases, `Hex {}`, FFI mismatch, Q1409), review, renumbering last.
- Open (owner): `work/digest/2026-12-25-release-059-roadmap.md`.
