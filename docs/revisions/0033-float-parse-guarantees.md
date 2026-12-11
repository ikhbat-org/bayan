# 0033 — Float parse guarantees

Status: draft (handoff 2026-12-03 F-R4; not applied)
Release: unscheduled
Sources: `docs/handoffs/2026-12-03-float-engine.md` §5 F-R4; revision 0015; `docs/float.md` (F1 corpus: long inputs, giant exponents)

## Problem

Revision 0015 makes `f64.tryParse` / `f32.tryParse` correctly rounded with `±∞` on overflow, but says nothing on input length, time or allocation, nor on zero with a huge exponent or the sign of an underflow. Those are where parsers have hung or allocated without bound (the 2.2250738585072011e-308 hangs, f128 fallbacks of about 1 ms per call). The current implementation `malloc`s a copy of any input of 64 bytes or more (`docs/float.md`, path 2).

## Decision

Add to revision 0015's text in SPEC §6.2:

1. **No input length limit.** Any length of the accepted form is read.
2. **Time linear in the input length**, with a constant independent of the digits' values. Digits past the 768th significant digit (f64; the f32 bound is derived by the engine) only set a sticky bit.
3. **No allocation.** `tryParse` does not use `context.allocator` and keeps no hidden heap buffer.
4. **Zero with any exponent is `±0`** (`0e99999999999999999999` is `0`), and exponent accumulation saturates, so huge exponents and long zero runs never wrap.
5. **Underflow keeps the sign:** `-1e-400` is `-0`; a value below half the smallest subnormal is `±0`, otherwise a correctly rounded subnormal.
6. **f32 is rounded once**, directly from the decimal, never through f64.

## Sections

§6.2 (the "Text → float" row and the paragraph after the conversions table).

## Codes

None.

## Sūq files

None.

## Effect on work already done

Points 1, 4, 5 and 6 already hold for `tryParse` (corpus: 0 parse diffs, including 100 000-digit inputs). Point 3 does not hold (the `malloc` copy), and point 2 is glibc's behaviour today. Both are met by the F2 engine. Float **literals** do not meet point 6 (finding F1-3), but this revision covers `tryParse` only, and literals follow it once F3 routes them through the engine.
