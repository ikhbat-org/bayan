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
For every exit of a fiber that owns a running streamed child — normal return, failure or cancel — and for every process abort, the child's process tree has exited, or the bounded kill-wait has expired and been reported, before the owner continues, and every live child's process tree is gone before the process exits (R10).

## Counterexample looks like
An owner returns without waiting while its child runs:

```bayan
{
    let child = Io.start("sleep", ["60"])   // streamed child handle, never waited on
    return
}
```

A run where the `sleep 60` process, or any process in its group, is still alive when the owner's caller resumes (or after the process exits) is the counterexample. As a runtime call sequence: the owner drops the `Child` handle or returns without calling `wait`, the kill-and-wait returns, and `kill(pid, 0)` on the child's pid still succeeds.
