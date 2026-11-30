---
id: L070
title: Result-cache gates run every part
status: proposed
release: unscheduled
sources: spec 020 R13
kind: guard
scope: tools/selfhost/result-cache.byn (the file guard), .github/workflows/*.yml, scripts/release/*.sh, scripts/selfhost/pre-push-laws.sh, docs/laws/*.md `check:` lines
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L070:'
---

## Statement
For every gate R13 names (a release, the nightly full tier, the laws gate and every law proof run, the pre-push gate, any merge to `main`) and every store content, the gate starts every part of `scripts/test.sh` with reuse off: no `hit` from lookup removes a part from the run. The guard fails, naming file and line, when any file it scans assigns `BAYAN_RESULT_CACHE=on`, assigns `record` outside `.github/workflows/result-cache-nightly.yml`, or when one of the gate scripts exists without `export BAYAN_RESULT_CACHE=off`. Every gate except the nightly full tier also records nothing.

## Counterexample looks like
A gate, a store holding a sound entry for a part, and the gate's log showing that part not started; or a scanned file with a forbidden assignment the guard passes.
