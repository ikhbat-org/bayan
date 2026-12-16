---
id: L067
title: No result-cache entry for a failed or barred part
status: retired
enacted: 2026-12-01
amended: 2026-12-01
release: unscheduled
sources: spec 020 R9, R11
kind: invariant
scope: tools/selfhost/result-cache.byn (`store`, `lookup`, admission and barring)
proof: tools/selfhost/result-cache.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L067:'
---

## Statement
After any sequence of `store`, `lookup`, `admit`, `evict` and `clean` calls, `<store>/v1/parts/<part>/` holds no entry from a non-`pass` outcome or for a part barred when written (`never`/`bar` row, known-flaky list, `state.json` including R10 differing outcomes); `lookup` of a barred part prints `miss`, whatever the store holds.


## Counterexample looks like
A sequence of calls, ending in a listing of `<store>/v1/parts/<part>/` that shows an entry written for a non-pass outcome or for a barred part, or a `hit` line for a barred part.

## Proof notes
Tests `L067: invariant: after a seeded sequence of store, lookup, admit, evict and clean, ...` (one fixture repo and store: golden on a `never` row, bayan on a `bar` row (the known-flaky list), parity barred in `state.json` by R10 differing outcomes and barred again after a `clean` or its `admit`, both the human's unbar, scripts always `fail`, and runtime an unbarred control that hits after its pass; seed 19's 30 calls store every part, admit parity and clean the store, and after each one `v1/parts/<part>/` holds no entry for the four and lookup of the three barred prints `miss <part>: barred: <reason>`) and `L067: an entry admitted before a bar row was added is never served; ...` (an admitted hit, then a `bar` row: lookup misses, store prints `barred: bar row: ...; not stored (R11)` and adds nothing, stats shows the bar; then a sound, admitted entry of the current key planted through `storeLocked` with an unbarred twin checkout's rows still misses on the bar). Break: result-cache.byn:128 `const barKinds: string[2] = ["never", "bar"]` changed to `["never", "never"]` (`rowBar` ignores `bar` rows) fails both tests, the first at result-cache.byn:4998 with `L067: lookup bayan after step 0, clean scripts: miss bayan: no entry, not miss bayan: barred: bar row: flaky on a loaded host`, the second at result-cache.byn:5029; undone.

## History
retired 2026-12-07: merged into L066
