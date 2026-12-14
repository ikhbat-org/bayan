# 0036 — `X is { } k` is an error (#123 step 3)

Status: applied (owner decision 2026-12-13, #123; parser shape per decision 023, pick (a), 2026-12-14)
Release: unscheduled (planned for 0.5.6; set at the version bump)
Sources: `docs/decisions/2026-12-14-023-is-empty-pattern-parser-error.md`; #123 steps 1–2 (BYN1080 `optionals.bind` and its fixes)

## Problem

`X is { } k` binds an optional with a pattern, a second spelling for what `let k = X ?? exit`, `is not null`, `if let` and `while let` already say. Steps 1–2 made it a style lint (BYN1080) and rewrote the sites; the form stayed legal, so it kept coming back.

## Decision

- A property pattern with no type, no properties and a designation (`{ } k`) is an error, BYN1093, wherever a pattern is parsed: `if`, `while`, `&&` chains, postfix `if`/`unless`, under `not`, parenthesized or not. A `case` or switch-arm pattern is exempt until Q1387 is answered: it has no other form that binds the non-null value.
- `X is { }` (no designation), `X is { a: 1 } k` and `X is T { } k` stay legal.
- Recovery: the form parses as before and does not stop semantics, so `bayan fix` still runs BYN1080's typed fixes and rewrites it (`if let k = X`, `let k = X ?? return …`, `while let k = X`, `if x is not null`). BYN1093 is not in `fixBlocking`.
- Outside `bayan fix`, BYN1080 is not reported where BYN1093 is; the error alone shows.
- The `optionals.bind` lint setting is accepted and ignored in 0.5.6 and removed in 0.5.7.

## Sections

- §6.5 *Patterns*: a sentence after the property-pattern rules.
- Appendix A: the removal is recorded as settled.

## Codes

- BYN1093 (new, parser error): `` `is { } k` is not Bayān; bind the optional with `if let k = …` ``.
- BYN1080 (`optionals.bind`): no longer reported by `bayan check`; it remains only as the fix provider inside `bayan fix`.

## Sūq files

None.

## Compatibility

Source using `X is { } k` no longer builds. `bayan fix` rewrites the forms BYN1080 fixes; the rest (`is not { } k`, `X is { } k && k > 1`, `X is { } k && ok`, `A && X is { } k` with an `else`, a multi-line `X`, `if unlikely` over a non-local `X`) are rewritten by hand.
