---
id: L061
title: A child process never survives its owner
status: proposed
release: unscheduled
sources: spec 027 R10
kind: invariant
scope:
---

## Statement
For every exit of a fiber that owns a running streamed child — normal return, failure, cancel, or controlled runtime abort — the child has exited, or the bounded kill-wait has expired and been reported, before the owner continues (R10). An abort the runtime cannot observe (`SIGKILL`, a crash) is outside this law. The child is the process `Io.start` started; on POSIX it shares the parent's process group, and processes it started itself are not tracked (Q1311 (a), 2026-12-06). There is no detached child until a detached API exists.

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
