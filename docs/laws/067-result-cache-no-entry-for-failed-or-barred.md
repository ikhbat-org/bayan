---
id: L067
title: No result-cache entry for a failed or barred part
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 020 R9, R11
kind: invariant
scope: tools/selfhost/result-cache.byn (`store`, `lookup`, admission and barring)
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L067:'
---

## Statement
After any sequence of `store`, `lookup`, `admit`, `evict` and `clean` calls, `<store>/v1/parts/<part>/` holds no entry from a non-`pass` outcome or for a part barred when written (`never`/`bar` row, known-flaky list, `state.json` including R10 differing outcomes, or declared input/command matching an enacted law's `proof:`/`check:`); `lookup` of a barred part prints `miss`, whatever the store holds.


## Counterexample looks like
A sequence of calls, ending in a listing of `<store>/v1/parts/<part>/` that shows an entry written for a non-pass outcome or for a barred part, or a `hit` line for a barred part.
