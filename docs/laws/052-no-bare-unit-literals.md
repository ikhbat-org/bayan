---
id: L052
title: No bare literals for units
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 028 R6, R15
kind: guard
scope: src/semantics/express.byn, src/semantics/express3.byn, src/semantics/calls4.byn
---

## Statement
A bare numeric literal (including `0`) never converts implicitly to a unit type or to `Uptime`: wherever a bare integer constant meets a unit or `Uptime` — initializing, assigning, returning as, passing as, a binary operand, a compound-assignment right side, or beside an `Uptime` value (the seven positions of task T55) — the compiler reports BYN3203 ("`{0}` has no unit; `{1}` needs a unit literal"), with a fix-it adding the unit's symbol when it has one (`0s`, `0g`) or wrapping with `Name(0)` when it has none (R6, D-U7), never BYN2208 and never a silent conversion. Scalar `*` (`3 * 250ms`) is checked first and stays valid, and `/` and `%` with a scalar and `*=` stay BYN2208 (D-U7), so none of them is a bare-literal site (`2s / 2` reports BYN2208, not BYN3203).

## Counterexample looks like
Any of the seven positions compiling without BYN3203, for example:

```bayan
let d: Duration = 500        // must report BYN3203 with the fix-it 500ns
let t = Uptime.now()
let x = t + 1                // must report BYN3203 (R15), not BYN2208
```

or one of them reported as BYN2208 instead.
