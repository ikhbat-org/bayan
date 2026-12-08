# 0029 — Generators (`yield` iterators), v1

Status: done (accepted: owner 2026-12-08, D1–D3 of `docs/specs/030-generators/030-spec.md`; built on `feat/030-generators`)
Release: unscheduled
Sources: spec 030 (R1–R14, D1–D3), Neon's review of 2026-12-07 (`docs/specs/030-generators/030-neon-counterexamples.md`), spec 023 #15b and OQ8; SPEC §2.4, §3.15, §7.4, §9.4 as they stood at revision 0028

## Problem

`yield` has been a keyword since round 2 (§2.4), but §7.4 never said what a generator returns or whether a borrow may cross a `yield` (spec 023 OQ8). Hand-written `moveNext`/`current` structs were the only iterators.

## Decision

1. A function whose own body (not a nested lambda) holds `yield e` is a **generator**. It declares `Seq<T>` as its return type (D1); `Seq<T>` is valid nowhere else in v1 (BYN2837). `Seq<T>` without a `yield` is BYN2838; `yield` in a function not declared `Seq<T>` is BYN2839, with a fix-it to the return type. Bare `yield` is BYN1087, whose help names `Fiber.yieldNow()`.
2. Calling a generator runs none of its body: it returns a value of a struct the compiler makes for that one function (shown `Seq<i32> (from evens)`), holding the parameters, a state number, the last item and every local of the body. `moveNext()` runs the body to the next `yield` and returns `true` with `current` set, or to the end and returns `false`, and keeps returning `false`. A bare `return` ends the sequence; `return e` is BYN2841. Reading `current` before the first item panics; after the end it returns the last item. A copy of the value copies its state.
3. v1 generators are free or `static`, non-generic functions (BYN2840). Parameters are copied into the value: `ref`, `out`, `rest` and every type that may borrow are BYN2842. Parameters, locals and the item type hold no value that needs cleanup (`unique` types, `Owned<T>`, collections, buffers, handles): BYN2844 for a parameter or local, BYN2845 for the item type, which also may not borrow (`Seq<string>` waits for v1.1).
4. **The OQ8 borrow rule.** A local, pattern binding or capturing lambda whose type may borrow, with a `yield` after it in its scope, is BYN2843, and so is a `for` over a borrowing value (a slice's span) whose body yields: the value may move between steps, so a borrow of its own storage would dangle. This is the generator form of the §13 suspend-point rule.
5. `yield` is not allowed inside a lambda, an `if never` block, or a `provide`, `scope` or `shield` block (BYN2846). A generator body has no `defer` of any form and no `using` (BYN2847). A generator cannot fail (D3): a `fails` clause, `fail`, `try`, `for try` and a partial `catch` are BYN2848. A generator whose value would contain itself, directly or through other generators, is BYN2849.
6. **Effects.** The call is pure. The generator's `uses` clause is the effect set of its `moveNext`, so the `for` that steps it takes those effects (§7.4); a generator never infers its effects. Only a generator without `uses` conforms to `IEnumerator` (whose `moveNext` is pure); an effectful one passed where `IEnumerator` is needed is BYN6016.

## Sections

§2.4 (the `yield` keyword), §3.15 (which types conform to `IEnumerator`), §7.4 (a **Generators** block), §9.4 (the borrow rule across `yield`). Spec 023 OQ8 is answered; `docs/STATUS.md` moves `yield` from `spec-only` to `built`.

## Codes

Added: BYN1087 (parser); BYN2837–BYN2849 (semantics); BYN6016 (effects). Changed: none (a generator that lets an error out reports BYN2848 where another function reports BYN2604).

## Sūq files

None: no Sūq file iterates a hand-written cursor that a generator would replace yet.
