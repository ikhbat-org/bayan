---
id: L071
title: Result-cache environment allow-list
status: proposed
release: unscheduled
sources: spec 020 R4
kind: guard
scope: scripts/test.sh (`scrubbed`, the `env -i` path), tools/selfhost/result-record.byn (the `Io.run` `env:` path)
check: bash scripts/test.test.sh && bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-record.byn --only 'L071:'
---

## Statement
For every part and every variable of the caller's environment that no `env` row of `scripts/selfhost/result-cache.tsv` names, a run whose results may be recorded or reused does not see that variable: it is absent from the environment of the part's process tree, through both scrubbing paths (`scripts/test.sh` under `BAYAN_RESULT_CACHE=on` or `record` once the key is computed, and `result-record.byn`). The variables each path adds on its own (`HOME`, `BAYAN_TEST_SHARD` under `--shard` and a fresh `BAYAN_CACHE` in `scripts/test.sh`; a fresh `BAYAN_CACHE` and `BAYAN_RESULT_CACHE=off` in `result-record.byn`) are the only exceptions, and each is named in its tool's header. Every allow-listed variable's value is part of the key.

Draft note (2026-12-01): `scripts/test.sh` passes `HOME` without an `env` row, so its value is not in the key today, and `result-record.byn` does not pass it. Calibration (spec 020 T13a) decides whether `HOME` becomes an `env` row; until then this statement's last sentence does not hold for `HOME`, which is why the law stays proposed.

## Counterexample looks like
A part, a variable the caller set that no `env` row names, and a line from the part's process tree showing that variable with its value.
