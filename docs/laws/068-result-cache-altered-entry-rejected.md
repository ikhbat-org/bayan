---
id: L068
title: Altered result-cache entry rejected
status: retired
enacted: 2026-12-01
release: unscheduled
sources: spec 020 R17, R20
kind: property
scope: tools/selfhost/result-cache.byn (`lookup`, entry checksum and judging)
proof: tools/selfhost/result-cache.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L068:'
---

## Statement
For an admitted, unbarred part's current-key entry, any byte change (flip, insert, remove, truncate, or field edit without updating its checksum) or any valid-checksum entry with an unknown format version, unparseable body, wrong part, or mismatched key/id makes the next `result-cache.byn lookup <part>` print `miss <part>: ...` naming why and delete that entry file.


## Counterexample looks like
An entry path, the byte offset and old and new byte (or the replaced field), and the `hit <part> <entry id>` line lookup printed, or a listing showing the altered file still present after the lookup.

## Proof notes
Test `L068: any byte of an admitted entry changed, or a re-summed entry of another version, body, part or key, is a miss naming why and deleted (R17, R20)`: golden admitted (one pass), then 48 rows written over its current-key entry, each looked up once: 12 flips, 12 inserts and 12 removals at offsets from a seeded LCG (seed 68), 6 truncations, the `count` and `inputs.key` fields edited without re-summing, and four re-summed with `t10Resummed` (version 2, an unparseable `tests` list, part `bayan`, the key one byte off under the current id) whose reasons are asserted exactly; every row must print `miss golden: <id>.json <why>` and leave no file. The cases are capped by the runner's 60 s limit (about 0.7 s a lookup). Break: result-cache.byn:1803 `Io.remove(path) catch {}` deleted fails at result-cache.byn:4628 with `row flip at 2643: .../golden/<id>.json is still there`; undone.

## History
retired 2026-12-07: merged into L066
