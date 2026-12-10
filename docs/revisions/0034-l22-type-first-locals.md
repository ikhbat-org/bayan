# 0034 — Type-first local and loop bindings (L22)

Status: applied (owner decision 2026-12-04, L22; spec text and codemod 2026-12-11)
Release: unscheduled
Sources: `docs/design/2026-12-04-approved-changes.md` (L22); `docs/handoffs/2026-12-10-2335-ccc-l22-type-first.md`; `docs/handoffs/2026-12-11-0300-ccc-l22-finish.md`; questions Q1329 and the L22 items in `docs/bayan-questions.md`

## Problem

Fields, parameters, returns and payloads put the type first (`Sku sku`, revision 0022 and §3.10), but locals and loop bindings put the name first (`let w: Grams = 0g`, `for x: Token in tokens`). A reader learns two orders for one kind of declaration, and the local form is the one most often written.

## Decision

- A local binding is `let T name [= e]`, `var T name [= e]` or `const T name [= e]`: the keyword leads, then the type, then the name. A loop binding is `for T name in e`.
- Untyped bindings are unchanged: `let w = 0g`.
- The name-first typed forms are input forms: `let name: T`, `var name: T`, `for name: T in e` and a typed local with no keyword (`T name = e`) are reported as BYN1043, and `bayan format` rewrites them.
- A typed local with no keyword has no keyword to say whether it may change. Its fix writes `var` when the block assigns the binding later, or passes it by `ref`, and `let` otherwise. Where the formatter cannot see that, it writes `var` (Q1329, the conservative choice).
- Module-level `const name: T` follows the same rule: the input form is `const name: T`, the normal form `const T name` (L22-3).
- Pattern bindings, `if let`, `catch` and `defer failing` are unchanged (L22-6).

## Sections

- §3 *Type first*: the exception for local bindings is removed.
- §7.1 *Bindings*: the examples and the paragraph on binding order.
- §7.4 *Loops*: the `for` example.
- Appendix A: L22 is recorded as settled.
- `docs/bayan-grammar.md` §5 *Local binding* row and its notes.

## Codes

- BYN1043 (input form): now also covers `let name: T`, `var name: T`, `for name: T in e` and a typed local with no keyword. The message and fix name the type-first form.
- No code is added or retired.

## Sūq files

None.

## Compatibility

The old local and loop forms still compile and report BYN1043 (an input-form diagnostic, as today for the other name-first forms). Source in the new forms does not build with a compiler from before this revision, which reads them as errors.
