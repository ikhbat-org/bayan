---
id: L066
title: Result cache single-change miss
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 020 R7, R18
kind: property
scope: tools/selfhost/result-cache.byn (`key`, `fingerprint`, `lookup`)
proof: tools/selfhost/result-cache.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L066:'
---

## Statement
For every admitted part that currently hits, a single change (1 byte or add/remove) to one declared input (`input` row, key group, `input.tsv`/`.ref`), `$BAYAN_EXE`, one `env` variable (set vs unset), toolchain version/executable/root, R8 tool/runner/list file, or injected fingerprint line (`os`, `osVersion`, `arch`, `cpus`, enacted-law `proof:`/`check:`, known-failures) makes `result-cache.byn lookup <part>` print `miss <part>: ...`.


## Counterexample looks like
A part, the one thing changed (file and byte, variable and both values, or fingerprint line and both values), and the `hit <part> <entry id>` line lookup printed after the change.

## Proof notes
Tests `L066: mutation: one declared input, toolchain part or fingerprint file changed after a recorded pass is a miss, restored a hit (T10, R7, R18)` (in process: the driver, every key group and `input` row file edited, added and removed, the `input.tsv`/`.ref` pointers and the store files they name, injected stand-in toolchains' version/executable/root, every R8 tool and list file, law `proof:`/`check:`, known failures) and `L066: mutation: one allow-listed variable, ...` (the built tool: each `env` row of the tree's lists set, changed and unset, and `osVersion`/`cpus` injected through `sw_vers`/`uname` and `getconf` stand-ins first on PATH). `os` and `arch` are the build's constants, so a host differing in one is injected as golden's entry with that fingerprint line replaced, re-summed and filed under its own id. Break: result-cache.byn:750 `result.append($"cpus: {cpus}")` changed to `result.append("cpus: ")` fails at result-cache.byn:4475 with `row host cpus: hit golden b4878dbe...`; undone.
