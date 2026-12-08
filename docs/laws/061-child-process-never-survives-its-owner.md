---
id: L061
title: A child process never survives its owner
status: enacted
enacted: 2026-12-08
release: unscheduled
sources: spec 027 R10
kind: invariant
scope:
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
