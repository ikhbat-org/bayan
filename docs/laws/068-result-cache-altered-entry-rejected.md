---
id: L068
title: Altered result-cache entry rejected
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 020 R17, R20
kind: property
scope: tools/selfhost/result-cache.byn (`lookup`, entry checksum and judging)
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L068:'
---

## Statement
For an admitted, unbarred part's current-key entry, any byte change (flip, insert, remove, truncate, or field edit without updating its checksum) or any valid-checksum entry with an unknown format version, unparseable body, wrong part, or mismatched key/id makes the next `result-cache.byn lookup <part>` print `miss <part>: ...` naming why and delete that entry file.


## Counterexample looks like
An entry path, the byte offset and old and new byte (or the replaced field), and the `hit <part> <entry id>` line lookup printed, or a listing showing the altered file still present after the lookup.
