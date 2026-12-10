# 0031 — `case:` on floats

Status: draft (handoff 2026-12-03 F-R2; not applied; default proposal below)
Release: unscheduled
Sources: `docs/handoffs/2026-12-03-float-engine.md` §5 F-R2

## Problem

SPEC §6.6 spells float text in lowercase (`1e15`, `nan`, `inf`) and offers `case:` as a format option, but does not say what `case: .upper` does to a float. Zig's new float formatter applies its case option to `inf`/`nan` only.

## Decision

Default proposal: `case: .upper` on `f32`/`f64` uppercases **every letter** of the text: `NAN`, `INF`, `-INF`, `1E15`, `1.5E-7`. One option means one thing on every type. Alternatives, listed for the owner: (a) only the special values (Zig); (b) reject `case:` on floats.

## Sections

§6.6 (**Floats**), §16.4 (the `case:` row).

## Codes

None if the default is taken. Alternative (b) would need a new diagnostic in the 2000–3999 range.

## Sūq files

None.
