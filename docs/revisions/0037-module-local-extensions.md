# 0037 — Module-local extensions (decision 033 P5)

Status: draft (for owner review, 2026-12-20)
Release: unscheduled
Sources: `docs/decisions/2026-12-19-033-particles-p1-p6.md` §5; `docs/design/2026-12-19-particles-with-into.md`; spec §4.3

## Problem

About 3,500 calls in `src/` pass the module's context as a plain first argument: `read(ref c, a)`,
`lowerExpr(ref l, operand, with: ref c)`. The context is the object of the call, so the reader has to skip it to
find the verb's real object, and the particle that follows it does not name a role. Bayān has methods for this, but
a struct's methods must be written inside the struct, and `Ctx` in `semantics` has thousands of functions spread
over dozens of files. Spec §4.3 has `extension`, but it is "not in 0.5" (BYN2022).

## Decision (proposed)

Allow `extension T { … }` in the module that declares `T`, and nowhere else.

1. **Where:** any file of the module that declares `T`. An `extension` of a type from another module, a generic
   extension (`extension<T>`) and `extension static` stay "not in 0.5" (BYN2022, unchanged).
2. **What it may hold:** methods and computed properties, written as in a struct body (`ref this`, `uses`, `fails`).
   No fields, no stored state, no `implements` (conformance keeps §3.15's rule: it is declared on the type).
3. **Resolution:** static, as a member of `T`. A member declared in the struct body and an extension member with the
   same name and receiver mode is a duplicate (the existing duplicate-member error). Instance members win only in
   the sense that an extension can never replace one.
4. **Visibility:** a `public` extension member is reachable from importers like any member of `T`; the default is
   module-private, as for any member.
5. **Nothing else changes:** overload rules, particles, borrow checking and the C output are those of an ordinary
   method (`T_method(T* this, …)`).

## Migration

A call is rewritten once, when its final form exists (decision 033 §5.1):

| Module | Context | ≈ Calls | Form after this revision |
|---|---|---|---|
| semantics | `Ctx` (own) | 2,101 | `c.read(a)` |
| emitter | `LCtx` (own) + `semantics.Ctx` | 533 | `l.lowerExpr(operand, with: ref c)` |
| parser | `Parser` (own) | 173 | `p.parseParams()` |
| sabk | `Ctx` (own) | 24 | `c.read(a)` |
| emitter, `Ctx` only | `semantics.Ctx` (foreign) | 325 | stays `lowerX(e, with: ref c)` (cleanup any time) |
| driver | `semantics.Ctx` (foreign) | 20 | stays `buildSchema(schema, with: ref c)` (cleanup any time) |

The rewrite is a `bayan fix` rule per module, file by file, each a mechanical commit with no behavior change (the
emitted C is byte-identical, since a method and a function with `ref this` lower the same way).

## Cost

- Parser: `extension` is already parsed, and semantics already walks extension members in places (parameter
  defaults, `src/semantics/binder.byn:1167`; attributes; conformance is BYN2811). Checked with 0.5.7: a plain
  `extension Box { … }` is refused with BYN2022. Work: bind the body's members into `T`'s member table when the
  module matches; one new diagnostic for an extension outside `T`'s module ("extend `T` in module `m`, which
  declares it"; next free 2xxx code, BYN2023 is taken).
- `diag/` cases: extension in the owning module (accepted), in another module (the new code), with a field, with
  `implements`, duplicate member. `run/` case: a public extension member called from an importer.
- The C seed must accept it before `src/` uses it: the rewrite waits one bootstrap regeneration.

## Open points for the owner

1. A new diagnostic code for "extension outside the declaring module", or BYN2022 with a new message.
2. Whether the migration of `semantics` (2,101 calls) waits for 0.6, to keep 0.5.9 diffs small.
