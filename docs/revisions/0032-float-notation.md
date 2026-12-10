# 0032 — A notation option for floats

Status: draft (handoff 2026-12-03 F-R3; not applied; recommendation: park)
Release: unscheduled
Sources: `docs/handoffs/2026-12-03-float-engine.md` §5 F-R3

## Problem

SPEC §6.6 has only the automatic notation (fixed for `1e-5 <= |x| < 1e15`, exponential outside it). Zig exposes decimal and scientific modes. Revision 0030 makes `digits:` always fixed, which covers "decimal places".

## Decision

Recommended: **keep it out** for now. A named option, for example `notation: .fixed / .scientific` (the name to be checked against GRAMMAR §1 and the particle rules), is added only when a real use shows up in the Sūq reference app. Until then `digits:` gives fixed notation and the default gives the automatic one.

## Sections

None while parked.

## Codes

None.

## Sūq files

None.
