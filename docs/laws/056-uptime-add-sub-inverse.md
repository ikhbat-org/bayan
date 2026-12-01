---
id: L056
title: `Uptime` addition and subtraction inverse
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 028 R15
kind: property
scope: src/semantics/express3.byn, src/emitter/cprint/builtin.byn
---

## Statement
For every `Uptime` `t` and every `Duration` `d` where `t + d` does not overflow, `(t + d) - t` always equals `d` and `(t + d) - d` always equals `t` (R15).

## Counterexample looks like
An `Uptime` and a `Duration` whose sum does not overflow, yet the inverse fails:

```bayan
let t = Uptime.now()
let d = 500ms
(t + d) - t == d    // must be true
(t + d) - d == t    // must be true
```

a pair where either comparison is `false`.
