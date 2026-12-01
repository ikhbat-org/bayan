---
id: L068
title: Altered result-cache entry rejected
status: proposed
release: unscheduled
sources: spec 020 R17, R20
kind: property
scope: tools/selfhost/result-cache.byn (`lookup`, entry checksum and judging)
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L068:'
---

## Statement
For every stored entry and every change to its bytes (a flipped, inserted, removed or truncated byte at any offset, or a whole field replaced), the next `result-cache.byn lookup <part>` does not print `hit` for that entry: it prints `miss <part>: …` naming why, and the entry file is gone afterwards. An entry with a valid checksum that names another part, or that is not the entry its id names, is rejected the same way.

## Counterexample looks like
An entry path, the byte offset and old and new byte (or the replaced field), and the `hit <part> <entry id>` line lookup printed, or a listing showing the altered file still present after the lookup.
