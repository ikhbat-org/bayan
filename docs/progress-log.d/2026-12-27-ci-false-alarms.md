## 2026-12-27: CI false alarms and red nightlies

From `docs/audits/2026-12-27-release-time-and-ci-failures.md`. No gate or bound changed.

Fixed:
- `windows-known-failures` says `not checked` (and still fails) when a Windows job was skipped or cancelled or a report is missing,
  instead of listing every absent listed test as `now passes`.
- The golden runner's bound test no longer counts the regular file `tmp/golden-history.tsv` (kept on purpose since efad607fec) as left-over
  scratch; a directory or link at that path still counts.
- A scheduled `laws-nightly` run takes `dev`, not `main`; its `commit` job reads the tip once for every job. GitHub reads the schedule's workflow from `main`, so this and the
  history fix reach the nightly only after the workflow is on `main`.
- `result-cache` verify no longer exits 2 on strace's `???()  = ?` line (golden shards 2-4 of run 51863057237): it bars the part,
  as the `<... ??? resumed>` form already does.

Diagnosed only:
- `result-cache-nightly` (run 51863057237): every golden test passed in all four shards; shard 1 is red on three
  `UNDECLARED:` reads of `.git` (`.git`, `tmp/.git`, `tmp/result-record/.git`), reader not yet identified. Zig's directory on
  `PATH` also yields many `VOLATILE:` bar rows. The bayan part fails on `bound: build frees the frontend before the C compiler
  starts`, which held 98 MB of its then 100 MB bound on wp1 (94 MB at de332f370). The build-memory fix (c06582783d) has since lowered
  it to 49 MB and the bound to 70 MB; the nightly itself was not rerun here.
- `bench-nightly`: `build_compiler` alloc_bytes against a 35.9 MB baseline: 36.3 MB (12-09), 43.7 (12-10), 46.9 (12-11), 54.4
  (12-14), 61.4 (12-23), 86.4 (12-24, `0d157fd04..de332f370`, alloc_calls 1570 -> 2101, check_s 7.5 -> 14.9), 91.1 (12-26). Source
  lines grew 43% over the period. `text_bytes` moved 1% in the 12-24 step, so that step is compile-time allocation, not code size.
