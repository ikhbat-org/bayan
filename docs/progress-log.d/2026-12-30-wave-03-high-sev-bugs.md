# 2026-12-30: Wave 0.3 high-severity infra, test, and memory-hygiene bugs

Audited and closed Wave 0.3 of `docs/plans/2026-12-29-063-release-0510-roadmap.md` on `fix/wave-03-high-sev-bugs`:

- **Already fixed on `dev` (re-verified):**
  - (a) `scripts/cleanup/remote-test-clones.sh` fail-closed `/proc/<pid>/cwd`, local-only `RTC_*` env guards, and `systemd --user` exemption (`be37c2db4d`, `6693276868`; `remote-test-clones.test.sh` pass).
  - (c) `tools/fuzz/region-gen.byn` 3 task blocks (`send`, `panicret`, `refnoise`) fixed and wired into `scripts/test.sh` `bayan` part (`429026b631`; 63/63 pass on `wp1`).
  - (e) `scripts/ci/pre-merge.sh` runs all gate scripts from `HEAD` instead of the merged tree (`c189c3a0a3`; `pre-merge.test.sh` pass).
  - (f) `src/driver/format.byn`, `layout.byn`, `walk.byn`, and `fix.byn` per-probe/per-file arenas and 64 MB peak RSS bounds (`fa035a6245`, `be5af2248f`).
- **Newly fixed:**
  - (b) Provisioned non-root user `sy` (`uid=1000`, linger enabled, pinned zig `0.17.0`) on `wlt1` WSL and updated `scripts/hosts/lib.sh` (`wsl -u sy -- bash -lc`) and `scripts/hosts/hosts.test.sh` (`6e2f52af54`). Verified `run.sh --host wlt1 setup` and all 13 previously root-failing permission `cli/` golden cases passing on `wlt1` (13/13 pass).
  - (d) Fixed `tests/cases/run/ide-p2-streams.byn` (`aa8bf7c8b7`) to locate `tests/cases/inputs/ide-p2-child.byn` by walking upward to root from `.` and `BAYAN_EXE` inside a scratch `Arena` instead of stopping at 6 levels (which caused golden mismatches with 0 findings under deeper or external `HARDEN_DIR` / `BAYAN_SCRATCH_DIR`), and updated `tests/cases/emit/run-c.sha256` and `tests/cases/FREEZE.tsv`. Verified on `wp1` under ASan (default, deep, and external `HARDEN_DIR`: 1/1 pass, 0 findings each) and LSan (183 B vs 684 B ratchet).
