# 030 — Generators (`yield` iterators), v1

Status: draft (owner picks D1–D3, then build)
Release: unscheduled
Sources: spec 023 #15b (OQ8), owner 2026-12-07
Answers: OQ8 (spec 023 #15b; owner 2026-11-17: "unbuilt until a revision defines the return type and the borrow rule").
Goal (owner, 2026-12-07): spec generators so they can be built today in one ccc branch.

## What a user writes

```csharp
Seq<i32> evens(i32 limit) {
    var i = 0
    while i < limit {
        yield i
        i += 2
    }
}

for n in evens(10) {
    print(n)              // 0 2 4 6 8
}

Seq<i64> squares(i64 count) {
    yield 0
    return if count < 2
    for i in 1..count {
        yield i * i
    }
}
```

A function whose body contains `yield e` is a **generator**. Calling it runs none of the body: it returns a value
that a `for` loop (or a manual `moveNext`/`current` loop) steps. Each `moveNext()` runs the body up to the next
`yield` and returns `true` with `current` set, or runs to the end and returns `false`.

## Design: state-machine struct, not a fiber

The compiler turns each generator into a struct holding a `state` number, `current`, the parameters and every local
of the body, plus a `moveNext(ref this)` whose body is the original body behind a jump table. No allocation, no
stack switch, no runtime support. Cost is visible: the value's size is the sum of its locals (Principle 1, no hidden
cost; Neon round 3 rejected a fiber-backed generator for the hidden stack). A hand-written iterator and a generator
compile to the same shape, which is what spec 023 #15b's property test checks.

## Requirements

- **R1 Return type.** A generator declares `Seq<T>` as its return type (spelling: D1). `Seq<T>` is not a type a user
  can name elsewhere in v1: it is valid only as a generator's declared return type. The value's real type is the
  compiler-made struct of that one function (diagnostics print it as `Seq<i32> (from evens)`). Locals take it by
  inference (`var g = evens(10)`). A `for` steps it through the pattern (`moveNext`/`current`, §7.4), which carries
  the generator's effects. It conforms to `IEnumerator` (`type Item = T`, usable by `where S : IEnumerator` code)
  **only when the generator is pure**: `IEnumerator.moveNext` is pure, so an effectful generator passed to generic
  code would run effects inside a pure caller (Neon HIGH). A `Seq<T>` parameter, field, or explicit local type
  annotation is an error in v1.
- **R1b Shape.** v1 generators are free (top-level) or `static`, non-generic functions. Generic generators
  (`Seq<T> take<T>(…)`) and instance-method generators (capturing `this`) are errors in v1.
- **R2 Generator detection.** A function is a generator iff its own body (not a nested lambda) contains a `yield`
  statement. `Seq<T>` declared on a function without `yield` is an error; `yield` in a function not declared
  `Seq<T>` is an error with a fix-it to the return type.
- **R3 `yield e` statement.** `yield e` is a statement (not an expression); `e` converts to `T` as a `return` value
  would. Bare `yield` with no value is a parse error that suggests `Fiber.yieldNow()`.
- **R4 Ending.** Falling off the end or a bare `return` ends the sequence: `moveNext()` returns `false`, and every
  later call returns `false` without running code. `return e` in a generator is an error.
- **R5 Parameters.** Parameters are copied into the value at the call. In v1 a generator's parameters are by value
  only: `ref`, `out`, `rest`, and every type that may borrow (the checker's `mayBorrow`: `string`, `Span<T>`,
  `ReadOnlySpan<T>`, text views, `dyn ref I`, function types, any struct holding one, §9.4 rule 8) are errors.
  (Rule 8 lets a later version accept borrows, binding the value to the referent's region.)
- **R6 Borrow rule across `yield` (the OQ8 rule).** A borrow of the generator's own storage cannot live across a
  `yield`: the value may be moved between `moveNext` calls, so the borrow would dangle. v1 rule: a local, pattern
  binding, or `for` iterable whose type may borrow (R5's list) is an error when a `yield` appears after its
  declaration and inside its scope; this covers the hidden span of `for x in a[0..3] { yield x }`, a `string` made
  from a `stackalloc` buffer, and a capturing lambda (its environment lives in the generator). `yield e` itself may
  hand out a `string` only when it does not borrow the generator's storage: in v1, `T` may not be a type that may
  borrow, so `Seq<string>` waits for v1.1. This is the generator form of the §13 suspend-point rule; fibers need no
  such rule because a fiber's stack never moves.
- **R7 Locals and items.** In v1 every parameter and local of a generator, and `T` itself, must be a type the
  compiler never drops: no `unique` types, no `Owned<T>`, no `List`/`Map` or other allocator-owned collections, no
  handles (`Task`, `Channel`, `Child`, `CancelSource`). An unfinished generator is then dropped by doing nothing,
  which is correct. `unique` items stay BYN2022 (by-value `current`).
- **R8 Forbidden placements.** `yield` is an error inside a lambda, an `if never` block, a `scope`, `shield`,
  `provide` or `context` block. A generator body may not contain any `defer` form (`defer`, `defer failing`,
  `defer panicking`, `defer canceling`) or `using` in v1: an abandoned generator would skip it, and `defer
  panicking` registers a handler in `moveNext`'s C frame that a `yield` would leave dangling. `yield` is allowed in
  `if`/`unless`, `switch` arms, `while`, `do`, and `for` bodies (including a `for` over another generator).
- **R9 Effects.** The call `evens(10)` is pure and allocates nothing. The generator's `uses` clause is the effect set
  of its `moveNext`, so a `for` over it takes those effects (§7.4 "the loop takes the effects … of the concrete
  `moveNext`"). Suspend points are allowed in the body once fibers reach `dev` (spec 027): `moveNext` then uses
  `suspend`, and cancellation unwinds through it like any call (R8 guarantees no `defer` is skipped). Until then
  the v1 tests use `console` and `alloc`.
- **R10 Failure.** v1 generators cannot fail (D3): a `fails` clause, or any body whose propagated error set is
  non-empty (`fail`, `try`, `for try`, a partial `catch (E.a)` that lets other cases through), is an error. A total
  `catch` inside the body is fine.
- **R11 Recursion.** A generator whose value would contain itself, directly or through any chain of generator
  values held in its locals (`a` holds `b()`, `b` holds `a()`), is an error (infinite size), with a help line
  saying to use an explicit stack. The check walks the full containment graph of generator struct types.
- **R12 `current` outside a step.** `for` never reads `current` before a `true` step. A manual read before the first
  `true` `moveNext()` panics (a zeroed `T` could break its `requires` or typestate); after `false` it returns the
  last yielded value.
- **R13 Independence.** Two values from the same generator step independently; copying a `Seq` value copies its
  state (it is a plain struct in v1).
- **R14 Tests.** Every new diagnostic has a `diag/` case, including each of Neon's counterexample programs
  (`tmp/fiber-guide/gen-neon.out`); `run/` cases cover R1–R4, R8 allowed placements, R9 (`uses console`), R12, R13;
  a property test checks that each of a set of
  generators produces the same sequence as a hand-written `moveNext`/`current` struct for seeded inputs (spec 023 #15b).

## Decisions for the owner

- **D1 Return-type spelling.** (a) `Seq<T>` (short, reads "sequence of T"; not used elsewhere in std);
  (b) `Iter<T>` (familiar from Rust); (c) `Yields<T>` (says how it is made, not what it is). Pick before T2.
  My pick: (a).
- **D2 Schedule.** Build now on its own branch off `dev`, merged to `dev` when green (independent of 027), or hold
  until after 0.5.0. The owner asked for "today"; this spec is shaped for that.
- **D3 Fallible generators.** v1 has none (R10). Adding `Seq<T> lines(…) fails E` needs `for try` over a fallible
  `moveNext`, which today works only for the `T? next(ref this) fails E` cursor shape (`run/for-try.byn`); it is a
  v1.1 item.

## Out of scope (v1.1+)

`Seq<string>` and other borrowing items, generic and method generators, `IEnumerator` for effectful generators
(needs effect-polymorphic interface members), borrowed parameters (rule 8), droppable locals with drop of an unfinished generator, `defer` in generators,
fallible generators, `Seq<T>` as a nameable parameter/field type (type erasure or `dyn`), async/suspend-across-
consumer streams, `yield` inside lambdas, generator methods with `ref this`.
