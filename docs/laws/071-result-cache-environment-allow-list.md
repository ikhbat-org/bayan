---
id: L071
title: Result-cache environment allow-list
status: retired
enacted: 2026-12-01
release: unscheduled
sources: spec 020 R4
kind: guard
scope: scripts/test.sh (`scrubbed`, the `env -i` path), tools/selfhost/result-record.byn (the `Io.run` `env:` path)
proof: scripts/test.test.sh
check: bash scripts/test.test.sh && bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-record.byn --only 'L071:'
---

## Statement
When scripts/test.sh (under on/record once the key is computed, R12) or result-record.byn invokes a part, both scrub caller env to only result-cache.tsv env rows (each keyed, R2/R4) plus fresh BAYAN_CACHE (R6) and, in result-record.byn, BAYAN_RESULT_CACHE=off; wp1-test.sh is outside scope until T16.


## Counterexample looks like
A part, a variable the caller set that no `env` row names, and a line from the part's process tree showing that variable with its value.

## Proof notes
Tests: scripts/test.test.sh's `L071` rows, which extend its on/record/off BAYAN_CACHE and allow-list case (on and record, two runs each, the runtime part a stub dumping its `env`; off leaves the caller's BAYAN_CACHE and LEAK; rows `unlisted` (LEAK and any name not an env row, BAYAN_CACHE or the shell's own), `rows` (every env row of the tree's lists set by the caller, its value or `l071-<name>`, but BAYAN_TEST_SHARD, which test.sh drops before any part unless `--shard` sets it for golden), `cache` (two runs: distinct, empty, in the run's log directory), `home` (a copy of test.sh beside the lists with and without the HOME row)) and result-record.byn's `L071: ...` block, the former T13 environment test extended (fake strace and fake part, one `Clause` row each for the unlisted caller variable, the rows PATH/BAYAN_EXE/HOME present and TEST_SH_RUNTIME absent when unset, a fresh BAYAN_CACHE per run, BAYAN_RESULT_CACHE=off, HOME absent with no HOME row). The caller variable in the byn test is the first of its own the rows do not name, since a test block cannot set one (no `Env.set`); off Linux the trace is the fake strace's; Windows skips through `fakesRun`. wp1-test.sh is out of scope (T16). Break: test.sh:294 `allow=" $(awk` changed to `allow=" HOME $(awk` fails `FAIL: L071 home without: HOME reached the part with no HOME row`; `env["HOME"] = Env.get("HOME")` added to result-record.byn `childEnv` fails at result-record.byn:765 with `L071 clause does not hold: HOME arrives only through its env row`; both undone.

## History
retired 2026-12-07: merged into L070
