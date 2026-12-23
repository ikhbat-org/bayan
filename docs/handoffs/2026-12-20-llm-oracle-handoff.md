# Bayān LLM-oracle handoff (2026-12-20)

Status: open; worked in Phase C order (tasklist T31). Phase A applied 2026-12-20 except A7 (with BYN2230, Phase C step 4) and A11–A13 (already in the docs).
Release: 0.5.8 (Phase A); the rest over the next builds
Sources: owner handoff of 2026-12-20 (moved here from the owner's Downloads)

**Goal:** make the spec, style guide and diagnostics a more reliable oracle for coding agents: one name per thing, no doc drift, machine-readable "why" in diagnostics, and a safe way to leave work unfinished.

**Rules for the executing agent**
- Match by text, not line number; lines move.
- Appendix A ("Settled; do not re-propose") is binding: `style.booleans`, `at` not `on`, `?` meaning only `T?`/`?.`/`??`/ternary, `I` prefix on interfaces. `?.` cannot be removed; it must be specified.
- One Phase A row = one edit; grep afterwards that the old text is gone.
- Every Bayān snippet touched must pass `bayan format` and `bayan check`.
- Colorless async: there is no `async` API anywhere. `suspend` is an effect; concurrency is `scope { spawn … }` + `join()`. Never introduce an async-named variant.

## Decisions

| # | Decision | Status |
|---|---|---|
| D1 | `select` is the one name; `map` on a std collection, span or sequence receiver is an input form on BYN2230 with a machine-applicable fix. User-defined `map` is untouched. | default, unconfirmed |
| D2 | Keep the `I` prefix (BYN2834 is a warning where your module silently wins over `core`). Rename std `Display` to `IDisplay`; `@derive(Display)` is unchanged. | default, unconfirmed |
| D3 | `???` is its own token; amend Appendix A. | default, unconfirmed |
| D4 | `bayan check --allow-holes` exits 0 when holes are the only errors. | default, unconfirmed |
| D5 | JSON field is `related`. | confirmed |

## Phase A: doc-drift patch list

| # | Where | Change |
|---|---|---|
| A1 | SPEC §3.16, bullet "A stored function type's `uses` clause…" | Rewrite: "`select` inherits its closure's effects, `suspend` included (§13), so there is no `trySelect` and no variant for effectful closures." |
| A2 | SPEC §14, bullet "Function-typed parameters…" | Rewrite: "`select` inherits its closure's effects; there is no `trySelect`, and waiting in a closure is `suspend`, not a different function (§13)." |
| A3 | SPEC §14 sample | `public List<U> map<U>(…)` → `select<U>`; `users.map(it.fetchName())` → `users.select(…)`, comment "this call also uses net, suspend". |
| A4 | STYLE `lambdas.it` and "Chains" (Do and Don't); GRAMMAR §6 `.map(it.price)`; GRAMMAR §9 "`map` covers both" | `map` → `select`. |
| A5 | STYLE "Member groups" (Do and Don't) | `public i32 count => lines.length` → `public i64 lineCount => lines.length` (BYN5105; `length` is `i64`, `i64`→`i32` is explicit). |
| A6 | STYLE "Wrapped parameter lists" (Do and Don't) | `quote(route, on: date)` → `quote(route, at: date)`. |
| A7 | DIAGNOSTICS BYN2230 | Add input form `map` → `select`, scoped per D1. |
| A8 | STYLE Naming bullet "kind never appears as a prefix (`I…`)" | Carve out interfaces: the `I` prefix is the one exception. |
| A9 | SPEC §16.4 `public interface Display` | → `IDisplay`. |
| A10 | SPEC §16.5 and GRAMMAR §8 (`rest ReadOnlySpan<Display>`) | Sweep by meaning: every use of the interface becomes `IDisplay`. |
| A11 | SPEC §2.4 particle list and label-position note | Add `with`, `into` (0.5.8). `through` stays "inclusive end" only. |
| A12 | SPEC §10 note "`for`/`as` keywords elsewhere, label position only" | Add `with`. |
| A13 | GRAMMAR §8 bullet "`for` is allowed in label position" | Add `with`. |
| A14 | SPEC `Untrusted` bullet | `comparisons` → `equals`. |

## Phase B: new spec text

### B1. `?.` (SPEC §3.6, replaces "(not in 0.5)" body; keep the "not in 0.5" status note)

```csharp
let label = order?.coupon?.code ?? "none"     // string? flattens; `??` yields string
let total = order?.discounted(try loadRate()) // loadRate() runs only if `order` is non-null
cart?.add(item)                               // error: `add` takes `ref this`
let c = order?.coupon                         // BYN2248 if `order` is known non-null
```

Rules:
1. `a?.m` evaluates `a` once. If it is null, the rest of the postfix chain and its arguments are skipped and the result is null.
2. The result is `U?`; a member of type `V?` yields `V?`, not `V??` (flatten).
3. `?.` through a `ref this` member is an error: mutation stays visible (`if a is not null { a.add(x) }`). A `void` member without `ref this` is allowed as a statement.
4. `try` covers the whole postfix chain including `?.` (§8). `?.` is a waṣl token (§2.5): no whitespace around it.
5. A `?.` on a receiver that is provably non-null is BYN2248 (warning, fix-it to `.`).

### B2. `???` typed hole (new section; amend Appendix A for the token)

- Lexing: maximal run of `?`. One is `?`, two is `??`, three is the hole, four or more is a lexer error.
- A hole is an expression of the expected type. Cascading errors from a hole are suppressed.
- A hole is an error in every build: `build`, `run`, `test` and `dist` exit 1. `check` exits 1 unless `--allow-holes` and holes are the only errors (D4).
- Distinct from `todo(…)`, which is a test pending marker (SPEC, testing section; match by text).
- New diagnostic code: the agent picks the next free `BYN` number and records it in DIAGNOSTICS.md.
- JSON (`--diagnostics json`) adds `hole`, omitted when absent:

```json
"hole":{"expected":{"type":"ParcelId","state":null,"role":"return"},
 "uses":{"allowed":["net","alloc","suspend"],"declared":true},
 "fails":{"allowed":["CarrierError"],"declared":true},
 "scope":[{"name":"order","type":"Order","state":"paid","binding":"param"}],
 "fits":[]}
```

`role`: `return|argument|initializer|assignment|condition`. `scope` is capped at 64 entries, nearest first.

### B3. `related` and `mismatch` (SPEC §21.2, additive)

```json
"mismatch":{"kind":"type","expected":"Guest","actual":"Guest?"},
"related":[{"role":"ends","file":"src/seat.byn","span":{…},"message":"`guest.take()` ends the narrowing here","step":1}]
```

- `related`: array, capped at 16, omitted when empty. `role` is `origin|use|ends|moved|call|declaration|limit`; `step` is optional and orders chains.
- `mismatch.kind` is `type|state|effects|error-set|label`. For `effects` and `error-set`, add `extra` and `missing` arrays.
- The internal diagnostic model already carries `related` (todo.md, 014 T4 review 3); this exposes it.
- First emitters: BYN2202 (narrowing ends), BYN3004 (borrow origin and later use), BYN6002 (call chain `step`s plus the `declaration` that lacks `uses`).

## Phase C: order of work

1. Phase A (docs only). Run the doc checks.
2. B3: `related`/`mismatch` in JSON, emitters BYN2202, BYN3004, BYN6002.
3. B2: lexer token, checker, `hole` JSON, `--allow-holes`.
4. A7 and A11: BYN2230 input form; `with`/`into` where not yet wired.
5. B1: write the spec text now; implement `?.` after it lands (it is "not in 0.5").
6. Document the agent loop: `bayan format && bayan check --diagnostics json`.

## Backlog (not part of this handoff)

- `bayan query`: thin layer over `expand`, `types` and the LSP.
- `@derive(Schema)` and a `kit.llm` library, blocked on comptime (§12).
- Wrap stdin `readAll`/`readAllBytes` in `Untrusted` now; decide `File.read` taint by path origin (Q1390). Add a `readAll` size cap.
- `bayan test --mutate --json`.
- Typestate dead-state check using the reserved BYN7013 (`FinalStateNotReached`).
- Settle Q1314 (`try f() catch g()` grouping).
- Build `Set`, generic aliases and `?.`.
- `align: .none` default: undecided, owner call.
