---
id: L070
title: Result-cache gates run every part
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 020 R13
kind: guard
scope: tools/selfhost/result-cache.byn (the file guard), .github/workflows/*.yml, scripts/release/*.sh, scripts/selfhost/pre-push-laws.sh, docs/laws/*.md `check:` lines
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L070:'
---

## Statement
The file guard fails (file, line) if scanned gate files set BAYAN_RESULT_CACHE=on, set record outside result-cache-nightly.yml (own store only, R21), or omit export BAYAN_RESULT_CACHE=off in gate scripts; under off/record lookup skips no requested part and off records nothing (excluding wp1-test.sh until T16).


## Counterexample looks like
A gate, a store holding a sound entry for a part, and the gate's log showing that part not started; or a scanned file with a forbidden assignment the guard passes.
