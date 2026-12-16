# 0030 — `digits:` on floats

Status: done (accepted: owner 2026-12-13, "F3: ok", items 1–7 as drafted from the handoff's §7.1 defaults; applied to SPEC §6.6 and §16.4 2026-12-13; built on `feat/float-f3-swap`, float F3)
Release: unscheduled
Sources: `docs/handoffs/2026-12-03-float-engine.md` §5 F-R1, §7.1; `docs/float.md` (F0 snapshot, findings F1-4, F1-5)

## Problem

SPEC §6.6 names `{x, digits: 2}` but does not define it for `f32`/`f64`. Today (`docs/float.md`, F0.5) the emitter rounds the f64 product `x * 10^n` half away from zero. So `{0.15, digits: 1}` prints `0.2` although the value is `0.1499999999999999944…`. Past `|x * 10^n| >= 9e15` it falls back to the shortest text (`{1e20, digits: 2}` is `1e20`), and for an f32 that fallback uses f64 digits. It keeps the sign for `-0.001` (`-0.00`) and drops it for `-0.0` (`0.00`). The compiler accepts `n` only in `0..=15`.

## Decision

`{x, digits: n}` on `f32` and `f64` prints the **exact decimal value of the binary float**, rounded once to `n` **fractional** digits:

1. **Ties to even**, on the exact binary value (IEEE 754, glibc `printf`, Go, Rust, Zig after PR 37793). Only exact binary fractions tie (`0.5`, `0.25`, `0.125`, `2.5`), so `{2.5, digits: 0}` is `2` and `{0.125, digits: 2}` is `0.12`. Decimal-looking halves such as `0.15` and `2.55` are not ties in binary and round to `0.1` and `2.5` under either rule. *Rejected alternative:* ties away from zero. It would look like `dec.rounded()` without behaving like it, since the two rules differ only on exact binary fractions. Floats keep IEEE rounding and `dec` keeps decimal rounding. The engine keeps the tie rule behind one function.
2. **Always fixed notation:** `{1e20, digits: 2}` is `100000000000000000000.00`. The §6.6 cutoffs apply to the shortest form only.
3. **The sign is kept** when a negative value rounds to zero, and for `-0.0`: `{-0.001, digits: 2}` and `{-0.0, digits: 2}` are both `-0.00`, as §6.6 prints `-0.0` as `-0` and as IEEE `printf` does. *Alternative:* `0.00` (readers may not expect the sign).
4. **`digits: 0`** prints no point: `{1.5, digits: 0}` is `2`, `{2.5, digits: 0}` is `2`.
5. **No cap on `n` in the spec.** Digits past fractional position 1074 (f64) / 149 (f32) are zero padding, so the cost stays linear in `n`. The compile-time limit of 15 (BYN2203) is an implementation limit to lift with the engine (F2.7).
6. `nan`, `inf` and `-inf` ignore `digits:`.
7. An `f32` is rounded from its own exact value (widening to f64 is exact, so the result is the same). The fallback to f64 shortest digits disappears.

## Sections

§6.6 (a **Floats with `digits:`** paragraph after **Floats**), §16.4 (the `digits:` row of the format spec table).

## Codes

None added. BYN2203's `digits` range text changes when the limit is lifted (implementation, not this revision).

## Sūq files

None: no Sūq file formats a float with `digits:` (it uses `dec` for money).

## Effect on work already done

Changes the output of `{x, digits: n}` for exact binary ties (`0.5`, `2.5`, `0.125`, `0.375`), for `-0.0`, for scaled values past `9e15`, and for the F1-4 cases. Goldens that pin today's output (`tests/cases/run/format-specs.*` and others with `digits:` on floats) change with the swap and are listed then.

Result at F3 (2026-12-13): no existing golden changed (none pins an exact binary tie, `-0.0`, a value past `9e15` or an F1-4 case with `digits:`). `tests/cases/run/float-digits` pins items 1–4, 6 and 7; `tests/float/known/contract-snapshot.stdout` was rerecorded (`docs/float.md`, F3).
