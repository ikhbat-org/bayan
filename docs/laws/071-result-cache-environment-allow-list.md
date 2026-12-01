---
id: L071
title: Result-cache environment allow-list
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 020 R4
kind: guard
scope: scripts/test.sh (`scrubbed`, the `env -i` path), tools/selfhost/result-record.byn (the `Io.run` `env:` path)
check: bash scripts/test.test.sh && bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-record.byn --only 'L071:'
---

## Statement
When scripts/test.sh (under on/record once the key is computed, R12) or result-record.byn invokes a part, both scrub caller env to only result-cache.tsv env rows (each keyed, R2/R4) plus fresh BAYAN_CACHE (R6) and, in result-record.byn, BAYAN_RESULT_CACHE=off; wp1-test.sh is outside scope until T16.


## Counterexample looks like
A part, a variable the caller set that no `env` row names, and a line from the part's process tree showing that variable with its value.
