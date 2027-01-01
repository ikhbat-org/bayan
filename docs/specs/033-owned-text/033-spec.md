# 033 — Owned text: `string` borrows, `Text` owns
Status: in progress (owner 2026-12-14: `string` + `Text`; 0.6.0 stage in `./033-plan.md`, *Scope of 0.6.0*; R5, R10 and the rest of R12 later)
Release: unscheduled (0.6 or later, after the 0.5.6 leak work: string free, memory ceiling)
Sources: Neon ask `neon-str-1214` (neon-think1, 2026-12-14, `tmp/memsafe/neon-str.out`, not tracked);
`docs/bayan-spec.md` §3.2, §9.3, §9.4, §16.4; Q31 in `docs/bayan-questions.md`.
Created: 2026-12-14

Decision: owner, 2026-12-14, after Neon's review (ask `neon-str-1214`). Rejected: one `string` with a
runtime owned/borrowed bit; `str` + `String`; `Owned<string>`; an ownership marker on `string`.

## Problem
Today one type, `string` (§3.2), holds both borrowed text (literals, slices, input buffers) and owned
text (results of `copy()`, `lowercased()`, interpolation). The compiler cannot tell which one a
variable or field holds, so it never frees on reassignment: every string reassignment leaks the old
string (Q31). On 2026-12-13 a 100,000-line probe grew to 71.5 GB this way. Readers have the same
problem: a signature returning `string` does not say whether the caller now owns new memory, and
`.copy()` calls are scattered to satisfy region checks without the type recording the result.

## Goals
- Reassigning or dropping owned text frees it exactly once; Q31 closes.
- Ownership of text is visible in every signature and struct field.
- Code that only reads text (parameters, literals, slices) does not change.
- Bayān's naming rule holds: lowercase built-ins are plain values, capitalised types own memory.

## Non-goals
- Reference counting or garbage collection for text.
- A mutable owned string (`StrBuf` stays the builder).
- Changing `string16`, `Symbol`, codecs' error behaviour, or UTF-8 validity rules.
- Arena-only string lifetimes.

## User stories
- As a Bayān programmer, I store a name in a struct field and replace it later without leaking.
- As a reader, I see from a function's return type whether it hands me new memory.
- As a library author, I accept `string` parameters and callers pass either a literal or a `Text`.
- As a maintainer of existing code, a tool rewrites my program to the new types.

## Requirements
- R1 `string` is the borrowed UTF-8 view: literals, slices, `trimmed()`, `parts`, `lines`, decoded
  borrowed bytes. A `string` value never frees memory and copies freely; region rules (§9.4) apply.
- R2 `Text` is an owned, immutable, valid-UTF-8 type that follows §9.3 ownership: it moves, it is
  disposed exactly once, and assigning over a place holding a `Text` disposes the old value.
- R3 A `Text` is accepted wherever a `string` is expected, as a borrow of the `Text` bounded by its
  owner's region; no call-site conversion is written.
- R4 A `string` never becomes a `Text` implicitly; the conversion is an explicit copy that allocates.
- R5 Every operation that allocates new text yields `Text`: `copy()`, `copy(to:)`, `lowercased()`,
  `uppercased()`, `replaced`, `padded`, `repeated`, interpolation `$"…"`, `joined`, `string(x)` and
  `string(n, as:)` formatting, `StrBuf.finish()`, owning decode of bytes. Operations that return a
  sub-range of their input yield `string`.
- R6 Every `string` operation that reads (length, search, comparison, iteration, splitting,
  slicing) is available on `Text` with the same result.
- R7 Equality and ordering between `string` and `Text` compare content, in any combination.
- R8 Storing borrowed text where owned text is required is a compile error naming the fix
  (`.copy()`); storing a `string` field keeps today's region rules.
- R9 Each new or changed rule has a diagnostic in 2000–3999 with a `diag/` case; each runtime
  behaviour (free on reassignment, free at scope end, move into a field or collection, borrow of
  a `Text` as `string`, every R5 producer) has a `run/` case.
- R10 A migration rewrite (`bayan fix`) converts existing programs: struct fields and locals that
  hold allocated text become `Text`; the compiler, std and site examples build and pass after it.
- R11 Debug builds report a double free or use-after-move of `Text` in the §9.3 panic format.
- R12 The spec (§3.2, §9.3, §9.4, §16.4), the book and the reference pages describe both types,
  with one example showing borrowed vs owned text.

## Acceptance criteria
- Given `var Text t = "a".copy()` reassigned 1,000,000 times in a loop, when run under the leak
  check, then no `Text` allocation is reported leaked and peak memory does not grow with the count.
- Given `void greet(string name)`, when called with a literal, a slice, and a `Text`, then all three
  compile with no conversion written.
- Given a struct field of type `Text` assigned from `line.trimmed()`, when compiled, then the
  error names `.copy()` as the fix.
- Given the 0.5.x compiler, std and site examples, when `bayan fix` runs, then the full test suite
  passes on the result and no hand edits remain beyond those the fix lists.

## Law candidates
- L-a Exactly-once: for every program accepted by the compiler and every run, each `Text`
  allocation is freed exactly once (no leak, no double free) — checked by the leak check over
  every `run/` case.
- L-b Borrow is free: for every `string` value produced by R1 operations, no heap allocation occurs.
- L-c Read parity: for every R6 operation and every input, the result on a `Text` equals the
  result on a `string` with the same bytes.

## Open questions
- (plan) Name of the explicit view, if one is needed beyond R3 (`t.view`?).
  Plan: none (settled decision 1).
- (plan) Whether `Text` literals exist (a literal is always `string` under R1; `"x".copy()` is the
  way to own one). Plan: no `Text` literal (settled decision 2).
- (plan) Placement and staging of the migration: one rewrite, or per module behind an edition (§19.4).
  Plan: staged, and the migration comes with R5 (settled decision 3); its release is the plan's question 1.
- (plan) Interaction with `Symbol`, `Map<string, V>` keys (owned keys likely `Text`), and FFI.
  Plan: in 0.6.0 a `Text` is refused as a `Map` key and at the C boundary (*Semantics*, "Refused by rules that exist");
  computed `Map<string, V>` keys are 0.6.1 (*Scope of 0.6.0*). `Symbol` is not settled there.
