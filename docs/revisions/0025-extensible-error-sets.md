# 0025 — Extensible error sets

Status: done (accepted: owner 2026-11-17, Rule 1 for `IoError` and Rule 2 for closed sets; text written 2026-11-28)
Release: unscheduled
Sources: owner 2026-11-17; spec 026 (`docs/specs/026-extensible-error-sets/026-spec.md` R1–R18, R27); SPEC §3.13 and §8 as they stood at revision 0024; spec 023 item #6; commits fe0ef3f1 and 11b3ca88

## Problem

1. A `catch switch` over an error set must name every case (BYN2410). Adding a case to a set therefore breaks every program that switches over it without a fallback arm. `IoError` mirrors what the operating system reports, so it gains cases: commit fe0ef3f1 added `IoError.alreadyExists` and was reverted by 11b3ca88 because it broke `tests/cases/run/io-missing-file.byn`, which names all eleven cases.
2. §3.13 already says that sets are closed unless marked `extensible`, which forces a fallback case, but no declaration form parses the marker: `union error extensible Fault { … }` is BYN1001.
3. §8 says user error variants are numbered from 13. `ParseError` takes 13 and 14, so user variants start at 15.
4. §8 does not say what is promised about error code numbers.

## Decision

1. **Marker.** `extensible` is a contextual keyword after the kind (§0 rule 12): `union error extensible Name { … }` and `union error extensible Name = A, B except .c`. Leading modifiers stay in front: `public union error extensible Name { … }`. `extensible union error Name` is BYN1044 with the corrected order as the fix. A set of any visibility may be marked.
2. **Inheritance.** A set is extensible when it is marked or when it is composed from at least one extensible set, with or without `except`. Marking a composition of closed sets makes the composition extensible and leaves its members closed.
3. **Fallback arm.** A `switch` or `catch switch` whose subject is an extensible set needs a fallback arm for each extensible set the subject is or is composed from: a `_` arm, `default:` in a statement `switch`, or a set arm naming the extensible set (`IoError e => …`). Naming every case that exists today does not satisfy it. A missing fallback arm is the error BYN2412, reported once per switch in place of BYN2410 for that set; closed members of a composed subject are still checked case by case under BYN2410. The rule applies in every package, including the one that declares the set. `catch value`, `catch return`, `catch { … }`, `catch (Set.case) …`, `try`, `fails` clauses and `==` on error values are unchanged.
4. **Which sets.** Mark a set that mirrors something outside the program: the operating system now; network, process and database conditions later. This is guidance, not a check. The built-in `IoError` is extensible; `Utf8Error`, `ParseError` and the other built-in sets are closed, and a user set is closed unless marked.
5. **Rule 2 for closed sets.** A closed public set gains a case only at a minor version, listed as breaking in `CHANGELOG.md`. This holds for built-in sets and is the convention for package authors. An extensible set may gain a case in any release; the changelog names the case.
6. **Rule 3 rejected.** New conditions do not arrive as `other(detail)` with a platform code: the meaning moves into numbers that differ by platform (17 is `EEXIST` on Linux and macOS and nothing a reader can name); the checker cannot catch a wrong number; the wave-brief lock (Q1140) needs "already exists" as a named branch; and promoting a code to a real case later makes every `.other(17)` test silently stop matching. `other` stays as the case for conditions not yet modelled.
7. **Numbering.** Built-in variants are numbered first, in declaration order: `IoError` 1 to 11 (`signaled` 10, `timeout` 11), `Utf8Error.invalidSequence` 12, `ParseError.badDigit` 13, `ParseError.overflow` 14. User variants are numbered from 15.
8. **What is not promised.** The number of an error case is not part of the language: no expression reads it, it is not the process exit code, and it may differ between two compiler versions. Adding a case to a built-in set shifts every later number.
9. **What is promised.** Case names, payload shapes, and the exit code given by `@exitCode` (1 when absent). C code that links the runtime uses the `BYN_IO_*` names from `bayan-rt.h` against the runtime of the same compiler version, and `BYN_RUNTIME_VERSION` is bumped by every change that moves a built-in code.
10. **Out of scope.** `enum open` and `extensible` on `enum` and `union` stay spec-only (spec 023 item #6) and keep their `(not in 0.4)` tag.

The marker and BYN2412 are built by spec 026 T2–T10; until then the compiler reports BYN1001 on the marker.

## Sections

- SPEC Header: `Revisions applied: 0001–0025`.
- SPEC §3.13: the `extensible` bullet split: `enum open` and `extensible` on enums stay `(not in 0.4)`; a new bullet states the marker, inheritance, the fallback rule (BYN2412), which sets to mark, Rule 2 and the rejection of Rule 3.
- SPEC §8: the built-in error set bullet gives `IoError` as extensible, `ParseError` 13 and 14 and user variants from 15; a new bullet says what is and is not promised about numbers.
- `docs/bayan-grammar.md`: `union error extensible` in the head-first declaration row and the error set bullet; `extensible union error` in the BYN1044 input-form row.
- `docs/STATUS.md`: the `extensible` row cites SPEC §3.13, revision 0025 and spec 026; header bump.
- `docs/bayan-style.md`, `docs/DIAGNOSTICS.md`, `docs/bayan-feature-history.md`: header bump to `0001–0025`, plus 0025 entries in `docs/bayan-feature-history.md`.
- `docs/specs/023-spec-catch-up/023-spec.md` item #6: the error-set part moves to spec 026.

## Codes

- BYN2412 added (semantics): "`{0}` is extensible, so this `{1}` needs a fallback arm", where `{0}` is the set and `{1}` is `switch` or `catch switch`. Its explain page and allocation land with spec 026 T4 and T5.
- BYN1044 gains the `extensible union error` input form.
- BYN2410 is not reported for an extensible set that BYN2412 covers.

## Sūq files

None affected. A Sūq set that mirrors an outside service (payment provider, carrier) is a candidate for the marker once it is built.

## Effect on work already done

- `IoError` becomes extensible (spec 026 T8), so every `switch` and `catch switch` over it needs a fallback arm. This is breaking once, and listed in `CHANGELOG.md`.
- The emitted error table, the runtime and every code number are unchanged: this revision adds no case.
- Spec 015 T15 part 2b (`IoError.alreadyExists`) is built after spec 026 and owes the renumbering to `IoError` 1 to 12, `Utf8Error` 13, `ParseError` 14 and 15, user variants from 16.

## Diff

The changes are applied directly to `docs/bayan-spec.md`, `docs/bayan-grammar.md`, `docs/STATUS.md`, `docs/bayan-feature-history.md` and `docs/specs/023-spec-catch-up/023-spec.md`.
