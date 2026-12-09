---
id: L065
title: A fiber stays on its worker
status: proposed
release: unscheduled
sources: spec 027 R15
kind: invariant
scope:
---

## Statement
For every program under `Io.Evented(workers: .perCore | n)`, every fiber's suspends resume on the worker that started it: no suspend point moves a fiber to another worker, and new work goes to the least-loaded worker (R15, phase 2).

## Counterexample looks like
A fiber started on worker 2 calls `Fiber.yieldNow()` and the scheduler resumes it on worker 5; the runtime trace naming each worker at start and at resume is the counterexample.
