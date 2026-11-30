---
id: L067
title: No result-cache entry for a failed or barred part
status: proposed
release: unscheduled
sources: spec 020 R9, R11
kind: invariant
scope: tools/selfhost/result-cache.byn (`store`, `lookup`, admission and barring)
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L067:'
---

## Statement
After any sequence of `store`, `lookup`, `admit`, `evict` and `clean` calls, the store holds no entry under `<store>/v1/parts/<part>/` that was written from a units row whose outcome is `fail`, `skip`, `timeout` or `crash`, and no entry for a part that was barred when the entry was written: a part a `never` or `bar` row of `scripts/selfhost/result-cache.tsv` names, a part barred in `<store>/v1/state.json`, or a part whose declared inputs or commands are named by a `proof:` or `check:` line of an enacted law. Lookup of a barred part prints `miss`, whatever the store holds.

## Counterexample looks like
A sequence of calls, ending in a listing of `<store>/v1/parts/<part>/` that shows an entry written for a non-pass outcome or for a barred part, or a `hit` line for a barred part.
