---
id: L052
title: No bare literals for units
status: enacted
enacted: 2026-12-01
release: unscheduled
sources: spec 028 R6, R15
kind: guard
scope: src/semantics/express.byn, src/semantics/express3.byn, src/semantics/calls4.byn
proof: tests/cases/diag/l052-bare-literal-positions.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'diag/l052-'
---

## Statement
A bare numeric literal (including `0`) never converts implicitly to a unit type or to `Uptime`: wherever a bare integer constant meets a unit or `Uptime` — initializing, assigning, returning as, passing as, a binary operand, a compound-assignment right side, or beside an `Uptime` value (the seven positions of task T55) — the compiler reports BYN3203 ("`{0}` has no unit; `{1}` needs a unit literal"), with a fix-it adding the unit's symbol when it has one (`0s`, `0g`) or wrapping with `Name(0)` when it has none (R6, D-U7), and with no fix-it where the error names a type with neither a literal spelling nor a constructor (today only `Uptime`: a comparison with it, or a literal on its left; owner, 2026-12-02, Q1308), never BYN2208 and never a silent conversion. Scalar `*` (`3 * 250ms`) is checked first and stays valid, and `/` and `%` with a scalar and `*=` stay BYN2208 (D-U7), so none of them is a bare-literal site (`2s / 2` reports BYN2208, not BYN3203).

## Counterexample looks like
Any of the seven positions compiling without BYN3203, for example:

```bayan
let d: Duration = 500        // must report BYN3203 with the fix-it 500ns
let t = Uptime.now()
let x = t + 1                // must report BYN3203 (R15), not BYN2208
```

or one of them reported as BYN2208 instead.

## Proof notes
The case holds 550 sites, all reporting BYN3203 and nothing else: eleven literals (`0`, `1`, `-1`, `2`, `9`, `60`, `500`, `1000`, `4294967295`, i64 max, u64 max) in each of initialize, assign, return, pass, binary (literal on each side, the eight `+ - == != < <= > >=` operators in rotation) and compound assignment (`+=`, `-=`) against `Seconds`, `Duration`, `Hours`, `Grams`, `Cents` (no symbol) and `Packets` (`u64`), and the same literals against an `Uptime` parameter with each of the eight operators, the literal on either side. The `.diag` was written by `BAYAN_UPDATE=1`; 473 of the 550 carry the fix-it (`0s`, `0ns`, `0g`, `Cents(0)`, ...); the 77 `Uptime` comparison and literal-on-the-left sites (express3.byn `t19` path) report BYN3203 naming `Uptime` with no fix-it.
Mutation: in src/semantics/express.byn:319 `kBare.kind == .integer` became `kBare.kind != .integer`; diag/l052-bare-literal-positions failed at expected line 1, `` error BYN3203: `0` has no unit; `Seconds` needs a unit literal ``, actual `` error BYN2202: expected `Seconds`, found `i32` ``.
Restored by copying the saved original back and rebuilding.
- Q1308, closed 2026-12-02 (a): 77 of the 550 sites (an `Uptime` compared with a bare literal, or a literal on the left of an `Uptime`) report BYN3203 naming `Uptime` with no fix-it, as the amended statement allows; the expected file records that. The BYN3203-never-BYN2208 claim holds at every site.
