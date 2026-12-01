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
proof: tools/selfhost/result-canary.byn
---

## Statement
For every consultation kind in the canary table (read, execute, failed lookup, directory listing, link, a child, a grandchild, a statically linked child, a relative open after `chdir` in a child, an `openat` relative to a directory fd, a read through a relative symlink), the canary that performs it, recorded with `strace -f -o` and parsed by `result-cache.byn parse-trace`, has that input's absolute path in the observed list. `result-canary.byn prove` writes `<store>/v1/recorder-proven` only when every canary and the control pass; when any canary misses its input, it writes no marker and exits non-zero, naming the canary. On a host without strace, or off Linux, the check reports that it did not run rather than passing.

## Counterexample looks like
A canary name, the absolute path it consulted, and the observed list without that path; or a `recorder-proven` marker written in a run where a canary missed its input.

## Proof notes
- Test `L069: every canary kind's input is observed absolute, a miss writes no marker and names the canary, a host that cannot record does not pass` in tools/selfhost/result-canary.byn. One row per `canaryKinds` entry (the statement's eleven kinds plus the control, in order, each with its probe source present): the canary's `place`d scratch and its recorded `strace -f -o` shape go through the real `parse-trace` (`canaryObserved`), every want (the canaries' own `canaryWant`) is held absolute, and the same shape with the input's call dropped is missed by the canaries' own `holds` (the control: `controlHeld` passes clean, fails on an invented read of `never`). The exec and chdir rows are the existing parse tests, renamed `L069: a trace whose probe execs a second binary ...` and `L069: a trace of a forked child that moves ...`.
- Real recording needs Linux strace; off Linux (this Mac) the row traces are written by the test, not recorded, and the live canaries run but miss. That miss drives the marker clause through the real `canaryOne` (every failure line starts `canary <kind>: `) and `provePass` forced to `run` (exit 1, a stale marker removed, none written); on a Linux host with strace the same lines assert exit 0 and the marker present when no canary failed.
- Did not run here: on Linux, `canaryHost` returning `fail` when strace is missing. It is covered through the injected verdict: `provePass` given `skip` or `fail` exits 1 and leaves no marker. On this Mac the live `skip` path is checked through `canaryHost` (its message says the host proves nothing) and `proveCommand` (exit 1, no marker) in the existing test renamed `L069: a prove run on a host that cannot record ...`.
- Break-test: in `proveFinish`, `if failures.length > 0 {` became `if failures.length > 12 {`. The check failed with `L069 provePass exit 0, 12 canaries failed` and `assert(failures.length == 0 || (passed == 1 && !Fs.fileExists(marker)))` at result-canary.byn:1686. A second mutation, `getdents64` observed as `lists` instead of `list` in result-cache.byn, failed at `assert(holds(lines, at: line))` (want `list <scratch>/dir`) at result-canary.byn:1656.
