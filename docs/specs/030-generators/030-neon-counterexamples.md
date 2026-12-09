# 030 — Neon's counterexample programs (review of 2026-12-07)

Status: done (record of the 2026-12-07 review)
Release: unscheduled
Sources: Neon (agy gem-think) review of `030-spec.md`, 2026-12-07. Each program below must become a `diag/` case
(R14, T4/T5) that the v1 checker rejects with the code noted. Line references are to `dev` on 2026-12-07 and may have
moved; search for the named function.

| # | Rule | Program | What goes wrong without the rule |
|---|---|---|---|
| 1 | R1 | `Seq<i32> loud() uses console { print("x"); yield 1 }` + `void drain<S>(var S s) where S : IEnumerator { for _ in s {} }` + `void pureFn() { var g = loud(); drain(g) }` | `IEnumerator.moveNext` is pure (`builtins.byn`), so an effectful generator passed to generic code runs `console` inside a pure caller. Fix in spec: only pure generators conform to `IEnumerator`. |
| 2 | R6 | `Seq<i32> g() { var a: i32[3] = [1, 2, 3]; for x in a[0..3] { yield x } }` | The lowered span temp points into `self->a`; moving `g` between steps dangles it. |
| 3 | R5/R6 | `Seq<string> g() { let b = stackalloc u8[8]; let s = StrBuf(b).finish(); yield s }` | `string` may borrow (`mayBorrow`); `s` points at the generator's own stackalloc and dangles on move. |
| 4 | R8 | `Seq<i32> g() { defer panicking { print("p") }; yield 1 }` | `defer panicking` pushes a handler from `moveNext`'s C frame; after `yield` a later panic longjmps into a dead frame (UB). |
| 5 | R6 | `Seq<i32> g(i32 k) { let f = () => k; yield 1; yield f() }` | A capturing lambda emits `&self->t_env`; copying or moving `g` between steps dangles `f.env`. |
| 6 | R11 | `Seq<i32> a() { var x = b(); yield 1 }` + `Seq<i32> b() { var y = a(); yield 2 }` | Mutual containment gives an infinite-size struct; `cprint/types.byn` breaks cycles by emitting an incomplete member by value. |
| 7 | R7 (+R6 for `string`) | `Seq<string> g(i32 n) uses alloc { yield $"{n}" }` then `var b = a` after step 1 | Interpolation hoists an owning `StrBuf` temp; copying the generator aliases its heap buffer. |
| 8 | R10 | `Seq<i32> g() { let _ = parse() catch (E.a) { 0 }; yield 1 }` | A partial `catch` propagates `E.b`, emitting an error return inside `bool moveNext` (invalid C). |
| 9 | R12 | `struct Pos { i32 v; requires v > 0 }` + `Seq<Pos> g() { yield Pos { v: 1 } }` + `let p = g().current` | Reading `current` before the first step forges `Pos { v: 0 }`; v1 panics instead (a `run/` case, not `diag/`). |

## Lowering traps (T6, not diagnostics)

Neon also listed lowering faults that no user program should reach once R5–R11 hold, but that T6 must avoid:

- Pointer temps from `hoistLvalue` (`isPointerTemp`, `T*`) and `void`/`never` locals cannot be plain struct fields:
  keep short-lived pointer temps as C locals (never live across `yield`) and skip `void`/`never` locals.
- Same-named locals in sibling scopes collide as struct fields: prefix hoisted fields with an index (`l0_x`, `t1`).
- `slot()` must not build `own_self->l0_x`; `debug()` must not print compiler fields (`state`, temps).
- Lower a generator call through a synthesized constructor function, not a call-site positional `BStructLiteral`
  (temps appended during lowering would shift positions).
- Expression temps that never span a `yield` (for example a `StrBuf` for interpolation) stay on `moveNext`'s C stack.

`switch (self->state)` plus `goto resume_k` into nested `if`/`for (;;)` blocks is valid C11 (no VLAs); narrowing and
`switch` statements (lowered to `if` chains) need nothing extra once pattern bindings are covered by R6.
