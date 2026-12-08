---
id: L040
title: Every case is reported once
status: enacted
release: unscheduled
enacted: 2026-11-18
sources: spec 019 R1, R2, R3
proof: src/driver/golden.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test --package src src/driver --only '--jobs 1 and --jobs 4 print the same report' && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test --package src src/driver --only 'L041:' && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test --package src src/driver --only 'a run without BAYAN_UPDATE leaves the cases directory'
kind: invariant
scope: src/driver/golden.byn, src/driver/test.byn
---

## Statement
The golden runner (`bayan test`) holds three guarantees, each for every cases directory:

1. For every cases directory, every case selection and every `--jobs` value, the golden runner reports exactly one result for each selected case and no result for any case outside the selection.

2. For every cases directory and every pair of job counts N and M, the golden runner's report with `--jobs N` equals its report with `--jobs M`, with elapsed times masked, for runs in which no case reaches its time limit.

3. For every golden run without `BAYAN_UPDATE` set, the cases directory is byte for byte the same afterwards: no file is created, changed or removed under it.

## Counterexample looks like
Any of the following.

1. A cases directory, a selection and a `--jobs` value, with a case that is reported twice, a selected case with no result, or a result for a case that was not selected.

2. A cases directory, N and M, and the first line where the two masked reports differ: a different verdict, a different order, or a diff body that differs.

3. A cases directory and a run without `BAYAN_UPDATE`, with a path under the directory whose bytes, presence or absence differ after the run.

## Proof notes
2026-11-18, test block "--jobs 1 and --jobs 4 print the same report…" in src/driver/golden.byn. Mutation: `for i in 0..mine.length` → `1..mine.length` in the jobs result loop (golden.byn:725), stage 1 rebuilt from it: the test failed at golden.byn:2108, report "3 passed · 1 failed · 4 golden cases" against 5. Restored with `git checkout --`.
