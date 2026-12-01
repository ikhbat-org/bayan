---
id: L069
title: Recorder canary completeness
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 020 R19
kind: guard
scope: tools/selfhost/result-canary.byn, tools/selfhost/result-canary/*.c, tools/selfhost/result-cache.byn (`parse-trace`)
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-canary.byn --only 'L069:'
---

## Statement
For every consultation kind in the canary table (read, execute, failed lookup, directory listing, link, a child, a grandchild, a statically linked child, a relative open after `chdir` in a child, an `openat` relative to a directory fd, a read through a relative symlink), the canary that performs it, recorded with `strace -f -o` and parsed by `result-cache.byn parse-trace`, has that input's absolute path in the observed list. `result-canary.byn prove` writes `<store>/v1/recorder-proven` only when every canary and the control pass; when any canary misses its input, it writes no marker and exits non-zero, naming the canary. On a host without strace, or off Linux, the check reports that it did not run rather than passing.

## Counterexample looks like
A canary name, the absolute path it consulted, and the observed list without that path; or a `recorder-proven` marker written in a run where a canary missed its input.
