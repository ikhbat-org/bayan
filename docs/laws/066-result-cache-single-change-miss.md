---
id: L066
title: Result cache single-change miss
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 020 R7, R18
kind: property
scope: tools/selfhost/result-cache.byn (`key`, `fingerprint`, `lookup`, `store`, `admit`, `evict`, `clean`, admission and barring, entry checksum and judging)
proof: tools/selfhost/result-cache.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L066:' && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L067:' && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L068:'
---

## Statement
The result cache never serves a false hit, in three parts:

1. For every admitted part that currently hits, a single change (1 byte or add/remove) to one declared input (`input` row, key group, `input.tsv`/`.ref`), `$BAYAN_EXE`, one `env` variable (set vs unset), toolchain version/executable/root, R8 tool/runner/list file, or injected fingerprint line (`os`, `osVersion`, `arch`, `cpus`, enacted-law `proof:`/`check:`, known-failures) makes `result-cache.byn lookup <part>` print `miss <part>: ...`.

2. After any sequence of `store`, `lookup`, `admit`, `evict` and `clean` calls, `<store>/v1/parts/<part>/` holds no entry from a non-`pass` outcome or for a part barred when written (`never`/`bar` row, known-flaky list, `state.json` including R10 differing outcomes); `lookup` of a barred part prints `miss`, whatever the store holds.

3. For an admitted, unbarred part's current-key entry, any byte change (flip, insert, remove, truncate, or field edit without updating its checksum) or any valid-checksum entry with an unknown format version, unparseable body, wrong part, or mismatched key/id makes the next `result-cache.byn lookup <part>` print `miss <part>: ...` naming why and delete that entry file.

## Counterexample looks like
Any of the following.

1. A part, the one thing changed (file and byte, variable and both values, or fingerprint line and both values), and the `hit <part> <entry id>` line lookup printed after the change.

2. A sequence of calls, ending in a listing of `<store>/v1/parts/<part>/` that shows an entry written for a non-pass outcome or for a barred part, or a `hit` line for a barred part.

3. An entry path, the byte offset and old and new byte (or the replaced field), and the `hit <part> <entry id>` line lookup printed, or a listing showing the altered file still present after the lookup.

## Proof notes
Tests `L066: mutation: one declared input, toolchain part or fingerprint file changed after a recorded pass is a miss, restored a hit (T10, R7, R18)` (in process: the driver, every key group and `input` row file edited, added and removed, the `input.tsv`/`.ref` pointers and the store files they name, injected stand-in toolchains' version/executable/root, every R8 tool and list file, law `proof:`/`check:`, known failures) and `L066: mutation: one allow-listed variable, ...` (the built tool: each `env` row of the tree's lists set, changed and unset, and `osVersion`/`cpus` injected through `sw_vers`/`uname` and `getconf` stand-ins first on PATH). `os` and `arch` are the build's constants, so a host differing in one is injected as golden's entry with that fingerprint line replaced, re-summed and filed under its own id. Break: result-cache.byn:750 `result.append($"cpus: {cpus}")` changed to `result.append("cpus: ")` fails at result-cache.byn:4494 with `row host cpus: hit golden c0936d6c...`; undone.
