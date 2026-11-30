---
id: L066
title: Result cache single-change miss
status: proposed
release: unscheduled
sources: spec 020 R7, R18
kind: property
scope: tools/selfhost/result-cache.byn (`key`, `fingerprint`, `lookup`)
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L066:'
---

## Statement
For every part with an entry stored from a recorded pass, and every single change to exactly one of the following, made after the entry was stored and with nothing else changed, `result-cache.byn lookup <part>` prints `miss <part>: …`, never `hit`:
- the content of one file an `input` row of `scripts/selfhost/result-cache.tsv` names, or of one file in a key group, or of one store entry a case's `input.tsv` or `.ref` pointer names; adding or removing such a file counts as a change;
- the content of the file `$BAYAN_EXE` names;
- the value of one variable an `env` row names, where set and unset are different values;
- one fingerprint line: os, osVersion, arch, cpus, a toolchain's version output, executable digest or root digest, the parts with no file, an enacted law's `proof:` or `check:` line, the known-failures digest, or the tool digest.

A one-byte change is a change.

## Counterexample looks like
A part, the one thing changed (file and byte, variable and both values, or fingerprint line and both values), and the `hit <part> <entry id>` line lookup printed after the change.
