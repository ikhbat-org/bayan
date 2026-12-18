## 2026-12-18 — coordinator: landings, owner picks, build tooling, 0.5.7 cut

- Landed and pushed: `Fs.entries` review fixes (lead-r1fc), closures on owned `dyn` function types (lead-zmz6,
  ed29aae724), `p.value` on number pointees (builder-jy1t, Q1397, 886babf883), the BYN2022 help line and the
  `readonly i32*` write case (builder-bcrd, afbfbb33a5).
- Owner picks recorded as decision 032: 0.5.7 ships `dev`; `bayan cc` phase A, the per-module C cache, the fiber
  test runner and Q1379 move to 0.5.8; Q1396 and Q1397 settled by coordinator and Neon agreement; particles in 0.5.8.
- Build tooling: the landing queue `scripts/agents/land-queue.sh` (single runner, heartbeat, STALLED status;
  replaces the `tmp/` scripts whose `pgrep -f` waiter matched itself and idled 4 hours overnight), fragment files
  (`changelog.d/`, `docs/progress-log.d/`), stage 1 built once per OS in CI, pre-push skipping a freeze-check
  pre-merge passed on the same tree, docs-check (m) for leftover conflict markers, the remote clone cleanup no
  longer blocked by the user's `systemd --user` on bayan-test01.
- Agent memory trimmed from 289 to 49 files and the global lessons file from 1112 to 449 lines (archived first).
