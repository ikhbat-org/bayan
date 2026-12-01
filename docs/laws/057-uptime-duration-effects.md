---
id: L057
title: Effect boundary for `Uptime` and `Duration`
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 028 R13, R14, R15
kind: guard
scope: src/semantics/effects.byn
---

## Statement
Calling `Uptime.now()` always requires the `clock` effect — a public caller without `uses clock` is rejected with BYN6002 (R14) — while unit, `Duration`, and `Uptime` conversions, comparisons, and arithmetic never require `clock` or `alloc` (R13, R15): a pure public function using any of them checks with no `uses` clause.

## Counterexample looks like
One of the two halves failing:

```bayan
import std.time

public Uptime leak() => Uptime.now()   // must report BYN6002; compiling silently is a counterexample
public Duration pad(Seconds s) => s + 250ms   // must compile with no uses clause; a BYN6002 here is a counterexample
```

so a pure `pad(2s)` (R13) or `start + 5s` (R15) demanded `clock` or `alloc`, or `leak()` read the clock without it.
