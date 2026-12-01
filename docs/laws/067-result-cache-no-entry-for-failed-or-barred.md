---
id: L067
title: No result-cache entry for a failed or barred part
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 020 R9, R11
kind: invariant
scope: tools/selfhost/result-cache.byn (`store`, `lookup`, admission and barring)
proof: tools/selfhost/result-cache.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L067:'
---

## Statement
After any sequence of `store`, `lookup`, `admit`, `evict` and `clean` calls, `<store>/v1/parts/<part>/` holds no entry from a non-`pass` outcome or for a part barred when written (`never`/`bar` row, known-flaky list, `state.json` including R10 differing outcomes, or declared input/command matching an enacted law's `proof:`/`check:`); `lookup` of a barred part prints `miss`, whatever the store holds.


## Counterexample looks like
A sequence of calls, ending in a listing of `<store>/v1/parts/<part>/` that shows an entry written for a non-pass outcome or for a barred part, or a `hit` line for a barred part.

## Proof notes
Tests `L067: invariant: after a seeded sequence of store, lookup, admit, evict and clean, ...` (three fixture repos, each its own store: a `never` row, a `bar` row (the known-flaky list), a part barred in `state.json` by R10 differing outcomes, re-barred after a `clean` or its `admit` since both are the human's unbar, a `fail` part, a part whose declared input `tools/extra/a.txt` (an `input` row) an enacted law's `proof:` names, the runtime part whose command `bash runtime/tests/run.sh` an enacted law's `check:` is, and an unbarred control that hits after three passes; seed 26's 30 calls, after each one no entry under `v1/parts/<part>/` for the six and `miss <part>: barred: <reason>` from lookup of the five barred) and `L067: an entry stored before a law naming a declared input was enacted is never served; ...` (an admitted hit stays a hit under a proposed law, then misses once the law is enacted, while store prints `barred: law proof ...; not stored (R11)` and adds nothing). Break: result-cache.byn:1864 `return lawBar(root, for: part, from: lists)` in `rowBar` changed to `return ""` fails both tests, the first at result-cache.byn:5052 with `L067: lookup golden (tmp/result-cache-t4/l067-proof) after step 0, lookup golden: miss golden: no entry, not miss golden: barred: law proof tools/extra/a.txt (docs/laws/067-x.md)`; undone.
