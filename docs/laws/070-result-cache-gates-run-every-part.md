---
id: L070
title: Result-cache gates run every part
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 020 R13
kind: guard
scope: tools/selfhost/result-cache.byn (the file guard), .github/workflows/*.yml, scripts/release/*.sh, scripts/selfhost/pre-push-laws.sh, docs/laws/*.md `check:` lines, scripts/test.sh (`scrubbed`, the `env -i` path), tools/selfhost/result-record.byn (the `Io.run` `env:` path)
proof: tools/selfhost/result-cache.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-cache.byn --only 'L070:' && bash scripts/test.test.sh && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-record.byn --only 'L071:'
---

## Statement
The result cache cannot change what a gate runs, in two parts:

1. The file guard fails (file, line) if scanned gate files set BAYAN_RESULT_CACHE=on, set record outside result-cache-nightly.yml (own store only, R21), or omit export BAYAN_RESULT_CACHE=off in gate scripts; under off/record lookup skips no requested part and off records nothing (excluding wp1-test.sh until T16).

2. When scripts/test.sh (under on/record once the key is computed, R12) or result-record.byn invokes a part, both scrub caller env to only result-cache.tsv env rows (each keyed, R2/R4) plus fresh BAYAN_CACHE (R6) and, in result-record.byn, BAYAN_RESULT_CACHE=off; wp1-test.sh is outside scope until T16.

## Counterexample looks like
Any of the following.

1. A gate, a store holding a sound entry for a part, and the gate's log showing that part not started; or a scanned file with a forbidden assignment the guard passes.

2. A part, a variable the caller set that no `env` row names, and a line from the part's process tree showing that variable with its value.

## Proof notes
Tests `L070: the guard fails each forbidden assignment and missing off export with its file and line, and passes the allowed ones (R13)` (a table of 40 one-file fixture repos: `on` and `record` in a workflow, `on` in result-cache-nightly.yml, `record` there allowed, `on`/`record` in a release script, pre-push-laws.sh and a law's `check:` line, an `off` workflow and law allowed, and for each of the 7 gate scripts the off export present, absent, commented out, and followed by an `on`; each row asserts the one `file:line` or `file: missing` failure, or none) and `L070: switch: ...` (scripts/test.sh in a fixture with a stand-in per part: unset and off run all 5 parts into an empty store and record nothing, each record run starts all 5, the last over an admitted store, and off over that store starts all 5 and leaves state.json and every entry name unchanged). wp1-test.sh is excluded until T16, as the statement allows. Break: result-cache.byn:287 `let s = stripped(line)` in `exportsOff` changed to `stripped(line).replaced("# ", by: "")` fails at result-cache.byn:3516 with `row scripts/release/package.sh ...: expected scripts/release/package.sh: missing ..., got 0`; undone.
