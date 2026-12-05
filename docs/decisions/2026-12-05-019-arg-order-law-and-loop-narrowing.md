# 019 — Argument order law (L072) and the 0.5 loop narrowing rule

Status: decided; record, 2026-12-05.
Release: unscheduled
Lands: L072 with BYN3004 (fix/arg-borrow-take); the loop rule with the 0.5 plan.
Sources: owner approval 2026-12-05 after Neon's review; plan 028 W1fix (`docs/plans/2026-12-04-028-if-let-field-narrowing.md`).

## 1. Argument order: enacted as L072

For every call, the effects of its arguments happen in source order, left to right. An argument that lends a place (a
value the emitter does not copy: not a `plainValue` in `src/emitter/lower.byn`, so `string`, `List`, `Map`, `StrBuf`,
their optionals and structs holding one; or any `ref` argument), including a method receiver `this`, may not be followed
by an argument of the same call that changes that place, a prefix of it, or a path extending it (BYN3004).

Found on 0.4.3 (both print `Bilal 1`, both now BYN3004):

```bayan
greet(guest, by: rename(ref guest))             // emits greet(l0_guest, rename(&l0_guest)), unsequenced in C11
greet(party, by: rename(ref party.host))        // emits greet(l0_party, rename(&l0_party.host))
```

Legal and kept: a value read before a later change (`show(a: xs is null, by: xs.take())`,
`count(ys.length, by: ys.take())`), and a change before a later read (`greet(rename(ref guest), by: guest)`: the
emitter stores `t1 = rename(&l0_guest)` before the call). Proof tests: the run cases for order3 (two effectful
arguments print `first`, `second`, `1 2`), order5 (the reverse order), and the `xs is null` / `ys.length` before
`take()` cases. The law file `docs/laws/072-*.md` lands with the BYN3004 branch, where those cases are added.

Neon called the `string` case a use-after-free. It is not: assigning a `string` copies a struct and frees nothing, so
the 0.4.3 bug is a wrong value. A `List` grown through a `ref` argument could free its old buffer, which is one more
reason the rule covers every lent type.

## 2. Loop narrowing rule for 0.5

Approved for the 0.5 plan, in place of a capped fixpoint. Single pass over the loop body before checking it:

- A write to a narrowed path `p` ends `p`'s narrowing only when the written value can be null; `take()`, a `ref`/`out`
  argument, a `ref this`/`move this` method and `move` always end it.
- The exemption covers only the exact path written. A write to a strict prefix of a narrowed path ends the narrowing of
  every path under it, whatever the value's type (`p = Party { host: null }` ends `p.host`).
- `a ?? b` counts as non-null only when `b` diverges (`break`, `return`, `continue`) or `b`'s declared type cannot be
  null.
- In the pre-scan a value counts as non-null only when it is one of: a non-null literal; `?? break`, `?? return`,
  `?? continue`; a local or parameter whose declared type cannot be null; a call whose declared return type cannot be
  null and is not a generic type parameter (`T` can be instantiated as `T?`). Anything else counts as possibly null.

Accepts `cur = cur.next ?? break`; stays sound on `b = a; a = null`.
