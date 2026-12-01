---
id: L069
title: Recorder canary completeness
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 020 R19
kind: guard
scope: tools/selfhost/result-canary.byn, tools/selfhost/result-canary/*.c, tools/selfhost/result-cache.byn (`parse-trace`)
proof: tools/selfhost/result-canary.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tools/selfhost/result-canary.byn --only 'L069:'
---

## Statement
For every consultation kind in the canary table (read, execute, failed lookup, directory listing, link, a child, a grandchild, a statically linked child, a relative open after `chdir` in a child, an `openat` relative to a directory fd, a read through a relative symlink), the canary that performs it, recorded with `strace -f -o` and parsed by `result-cache.byn parse-trace`, has that input's absolute path in the observed list. `result-canary.byn prove` writes `<store>/v1/recorder-proven` only when every canary and the control pass; when any canary misses its input, it writes no marker and exits non-zero, naming the canary. On a host without strace, or off Linux, the check reports that it did not run rather than passing.

## Counterexample looks like
A canary name, the absolute path it consulted, and the observed list without that path; or a `recorder-proven` marker written in a run where a canary missed its input.

## Proof notes
Test `L069: prove passes every canary of the table and the control before it writes the marker; a missed input writes none and names its canary; off Linux or without strace it did not run (R12, R19)`: the statement's eleven kinds and the control are a table asserted equal, row by row, to `canaryKinds`, the list `prove` runs. With strace on Linux, one `provePass` runs every canary (each builds its probe, records it with `strace -f -o`, parses the trace with `result-cache.byn parse-trace` and wants its input's absolute path) and must exit 0 with the marker written; then the read canary run with a want of a path it never touched must fail as `canary read: read <path> is not in the observed list: ...`, and `proveFinish` with that line must exit 1 and leave no marker. Off Linux, or on Linux without strace, the live canaries cannot run: `provePass` with the host's verdict must remove a stale marker and exit 1 with a message naming strace, and the test then ends with `todo(message)`, so the check reports pending, not passed. The strace branch was not run for this proof (macOS host). Break: result-canary.byn:802 `provenRemove(Path.combine(store, "v1"))` in `proveStopped` deleted fails at result-canary.byn:1354 with `assert(!Fs.fileExists(marker))` false; undone.
