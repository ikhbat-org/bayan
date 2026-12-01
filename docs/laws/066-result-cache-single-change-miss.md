---
id: L066
title: Result cache single-change miss
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 020 R7, R18
kind: property
scope: tools/selfhost/result-cache.byn (`key`, `fingerprint`, `lookup`)
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L066:'
---

## Statement
For every admitted part that currently hits, a single change (1 byte or add/remove) to one declared input (`input` row, key group, `input.tsv`/`.ref`), `$BAYAN_EXE`, one `env` variable (set vs unset), toolchain version/executable/root, R8 tool/runner/list file, or injected fingerprint line (`os`, `osVersion`, `arch`, `cpus`, enacted-law `proof:`/`check:`, known-failures) makes `result-cache.byn lookup <part>` print `miss <part>: ...`.


## Counterexample looks like
A part, the one thing changed (file and byte, variable and both values, or fingerprint line and both values), and the `hit <part> <entry id>` line lookup printed after the change.
