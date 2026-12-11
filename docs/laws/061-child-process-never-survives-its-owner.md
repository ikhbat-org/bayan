---
id: L061
title: A child process never survives its owner
status: enacted
enacted: 2026-12-08
release: unscheduled
sources: spec 027 R10
kind: invariant
scope: runtime/bayan-rt.c (byn_child_drop, byn_kill_all_children, byn_child_on_fatal)
proof: tests/cases/run/child-drop-kills.byn
check: mkdir -p tmp/l061 && for t in child-abort child-signal child-signal-twice child-reaped; do ${CC:-cc} -std=c11 -fwrapv -ffp-contract=off -w -O0 -DBYN_DEBUG -I runtime runtime/tests/$t.c runtime/bayan-rt.c -o tmp/l061/$t -lm -ldl && tmp/l061/$t >/dev/null || exit 1; done && bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'run/child-drop-' --only 'run/panic-kills-children' --only 'run/scope-child-failed-canceled'
---

## Statement
For every exit of an owner holding a running streamed child (normal return/drop, failure, cancel, panic/OOM abort, or unhandled `SIGINT`/`SIGTERM`/`SIGHUP`/`SIGQUIT`), the child started by `Io.start` has exited (or, if unkillable or ignoring a forwarded signal, the bounded wait expired and on terminating signals stderr reports its pid, program, and kill command) before the owner continues or the process exits (R10). Unobservable parent deaths (`SIGKILL`, crash) and processes started by the child are outside this law (Q1311 (a), 2026-12-06).

## Counterexample looks like
An owner returns without waiting while its child runs:

```bayan
void owner() uses process, suspend, alloc fails IoError {
    let args: string[1] = ["60"]
    let child = try Io.start("sleep", args.span)   // streamed child handle, never waited on
    // returning drops `child`; the child must be gone before the caller resumes
}
```

A run where the `sleep 60` process is still alive when the owner's caller resumes (or after the process exits) is the counterexample. As a runtime call sequence: the owner drops the `Child` handle or returns without calling `wait`, the kill-and-wait returns, and `kill(pid, 0)` on the child's pid still succeeds.

## Proof notes
Broken three ways in runtime/bayan-rt.c, each restored with git checkout (2026-12-08, macOS): no forwarding kill in byn_child_on_fatal → child-signal fails ("forward int-sent:1"), child-signal-twice fails; byn_kill_all_children kills nothing → child-abort fails ("children-gone:no"); byn_child_drop skips byn_child_kill → child-reaped fails ("running kills:0"). The run cases cover drop on return and block exit, cancel while parked, panic, and a failed sibling cancelling the owner.
