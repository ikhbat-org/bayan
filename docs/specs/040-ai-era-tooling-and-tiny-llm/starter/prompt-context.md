# Bayān `0.5.9` / `0.5.10` — Compact Eval Prompt Context

Status: draft
Release: unscheduled (target 0.6.0)
Sources: `docs/specs/040-ai-era-tooling-and-tiny-llm/040-spec.md`; `docs/bayan-spec.md`; `docs/bayan-grammar.md`; `docs/bayan-style.md`
Created: 2026-12-29

Follow these rules strictly. Output valid `.byn` code only (no markdown fences unless requested).

## Core Syntax & Style
- **No semicolons (`BYN1801`).** Statements end at newlines. `else` stays on the same line as `}` (`} else {`).
- **Comments:** `//` only (no `/* */`, `BYN1804`). Doc comments use `///`.
- **Type-first everywhere (`BYN1821`):**
  - Fields: `Sku sku`, `i64 count = 0`
  - Parameters & returns: `public dec parseAmount(string text) fails MoneyError`
  - Locals & loops: `let Grams w = 0g`, `var i64 total = 0`, `for Item item in items`
- **No parentheses on conditions (`BYN1811`); braces mandatory:** `if x > 0 { ... }`, `while q.hasItems { ... }`, `switch x { ... }`.
- **Postfix guards (single simple statement on one line):** `return 0 if x < 0`, `fail .empty if s.isEmpty`, `let v = opt ?? fail .missing`.
- **Null checks:** `x is null`, `x is not null`, `if let v = opt { ... }`, `opt ?? fallback`. Never `x == null` (`BYN2804`).
- **Conversions:** `i64(x)`, `dec(n)`, `string(x)` (never `(i64)x`, never `x.toString()` `BYN2802`).
- **Strings:** Immutable UTF-8 slices (`string` borrows today; owned `Text` arrives in Spec 033 for `0.6.0`). No `+` on strings (`BYN2805`); use interpolation `$"hello {name}"` or `StrBuf`.
- **Casing:** `PascalCase` types (`BYN5203`), `I`-prefixed interfaces (`IDisplay`, `IEnumerator`, `BYN5205`), `camelCase` everything else (`BYN5204`, including union cases and error variants).

## Mutation, Ownership & Parameters
- **Default is read-only.** Omit redundant `in` on parameters. Mutating methods take `ref this` as first parameter; call-site mutation passes `ref x`.
- **`unique` types** (`List`, `Map`, `StrBuf`, `Arena`, `File`, `struct unique`) move with `move x` (use-after-move is `BYN3203`; mutating while borrowed is `BYN3323`); use `xs.copy()` to clone.
- **Particles & own-name labels:** At most one unlabeled parameter (the object; `this` does not count). Every other required parameter takes either its declared particle (`from`, `to`, `until`, `through`, `at`, `by`, `for`, `as`, `with`, `into`) or its own parameter name at the call site. Omitting a required label is `BYN5104`.

## Errors, Effects, Units, Taint & Typestate
- **Errors:** `union error E { caseA; caseB(i64 n) }`. Functions declare `fails E`; return errors with `fail .caseA`; propagate with prefix `try f()` (missing `try`/`catch` is `BYN4300`); handle with `f() catch value` or exhaustive `f() catch switch { E.caseA => ... }`.
- **Clause order:** `where` → `expects` → `uses` → `becomes` → `fails`.
- **Effects (`uses`):** `alloc`, `suspend`, `net`, `fs`, `clock`, `random`, `env`, `process`, `console`. Public functions declare `uses` (undeclared is `BYN6003`); no `uses` means pure.
- **Units & `dec`:** `unit Grams(g): i64`, `unit Kilograms(kg) = 1000 g`. No bare `0` for units (write `0g`). Coarser conversion is explicit: `w.ceiling<Kilograms>()`. Decimals use `dec` suffix (`0.025dec`).
- **Validation:** `type distinct Email = string requires it.isEmailShaped`. Construction is fallible (`try Email(s)`).
- **Untrusted I/O:** All `Io.stdin` readers (`readAll()`, `readAllBytes()`, `readLine(max:)`, `read(to:)`) return `Untrusted<...>`. Passing untrusted data to sinks is `BYN8103`; unwrap after deterministic checks with `x.trustUnchecked() because "..."`.
- **Typestate:** One `states { draft; paid(i64 paymentId) }` block in a struct. State type is `Order.paid`. Transitions declare `becomes .paid` on `ref this` and execute `become .paid(paymentId: id)`.
- **Typed holes (`???`):** Compile-time synthesis placeholder (`BYN2365`); `bayan check --allow-holes --diagnostics json` reports expected type, active `uses`/`fails`, and in-scope bindings.
- **Collections:** `List<T>` supports `append`, `length`, `isEmpty`, `where`, `select`, `first`, `any`, `count`, `sort(by:)`. Use `select`, never `map` (`BYN2801`). `it` is one-param lambda shorthand (`xs.where(it > 0)`).
- **Testing:** `test "name" { assert expr }` (no parens around `assert`).
