# 030 — Plan
Status: done (v1 shipped in 0.5.0)
Release: 0.5.0
Sources: ./030-spec.md
Spec: ./030-spec.md

## Approach
Lower a generator into a struct plus a `moveNext(ref this)` that re-enters the body through a jump table, reusing two
paths the compiler already has: the lambda environment (captured locals are read through an env, not as C locals:
`src/emitter/lower.byn:163` `note`, `src/emitter/lowerexpr.byn:471-512`) and the label/goto IR the `for` lowering
uses (`src/emitter/lowerstmt.byn:773` `lowerUserFor`, `t3Label`, `t3GotoIfNot`). In generator mode every local and
every lowering temp (`newTemp`, `lower.byn:178`) is a field of the struct, so the C output has no C locals whose
initialisation a `goto` could skip; jumping into nested blocks is then valid C11.

Rejected: a fiber per generator (hidden stack and allocation, Neon round 3); a source-level desugar to a hand-written
struct (Bayān has no `goto`, so loops with a `yield` inside cannot be rebuilt in source).

## Changes by area
- **Spec text** — `docs/bayan-spec.md` §7.4 (new "Generators" block after "Fallible iteration"), §2.4 note on
  `yield`, §9.4 rule list (R6 as the generator form of the suspend-point rule), §3.15 (`Seq<T>` conforms to
  `IEnumerator`); `docs/revisions/0028-generators.md`; spec 023 OQ8 marked answered; `docs/STATUS.md` `yield` row
  (R1–R13).
- **Parser** — `src/parser/`: `yield e` statement node (today BYN1002 "expected an expression, found keyword yield");
  bare `yield` → new BYN1xxx with "did you mean `Fiber.yieldNow()`". `Seq<T>` parses as an ordinary generic type (R3).
- **Semantics** — `src/semantics/`: mark a function as a generator when its own body holds a `yield` (R2); resolve
  `Seq<T>` only in a generator's return position (R1); synthesize the state struct type (fields: `state i32`,
  `current T`, parameters, locals) and its `IEnumerator` conformance with `type Item = T` (binder3 already resolves
  `moveNext`/`current` for `for`); check R4–R11 with new codes in the next free 2000–3999 slots; effects (R9) through
  the existing `uses` inference (`src/semantics/effects.byn`).
- **Lowering details (Neon review)** — hoisted fields are index-prefixed (`l0_x`, `t1`) so sibling-scope locals
  with one name do not collide; `void`/`never` locals get no field; temps whose live range does not cross a `yield`
  (expression temps, `hoistLvalue` pointer temps, interpolation `StrBuf`s) stay C locals of `moveNext`, declared at
  its top, so a goto skips no initialisation; `moveNext` emits no `f.locals` C declarations for hoisted ones; the
  compiler fields (`state`, temps) are left out of `debug()` output; the call goes through a synthesized constructor
  function, not a call-site struct literal (positional literals break when lowering adds fields).
- **Lowering** — `src/emitter/`: (1) the call lowers to a constructor setting `{ state: 0, params… }`; (2) a synthesized
  `moveNext` lowers the body with every local and temp redirected to `this` fields (the capture/env path), prologue
  `switch state { 0 → start, k → resume_k, done → return false }`; `yield e` → `this.current = e; this.state = k;
  return true; resume_k:`; end of body and bare `return` → `this.state = done; return false`.
- **C printer** — `src/emitter/cprint/`: only what the lowering needs that does not exist (a `switch` on the state
  with gotos, if `t3` has no such node; otherwise none).
- **Tests** — `tests/cases/run/generator-*.byn`, `tests/cases/diag/generator-*`, a property test (`.test.byn` beside
  the lowering) comparing generator output to hand-written structs for seeded inputs (spec 023 #15b).
- **Docs** — `site/content/` book chapter on loops and `whats-new.page` ride the next release commit.
- **Bootstrap** — regenerate `bootstrap/bayan.c` per the land rule, separate commit.

## Risks & mitigations
- **Goto into a block skips a C initialisation** → every local and temp is a struct field (checked by an `--emit-c`
  inspection in one run case and by `-Werror` in the C build).
- **Lambda-in-generator** → a capturing lambda's value points at its env inside the generator struct
  (`cprint/expr.byn:214`, `&self->t_env`), so R6 rejects one live across a `yield`; a non-capturing lambda is fine.
- **Neon round (2026-12-07, `tmp/fiber-guide/gen-neon.out`)** found 8 HIGH holes in the first draft (effects via
  generic `IEnumerator`, hidden spans, `string`/`dyn ref`/function borrows, `defer panicking`, lambda env, mutual
  recursion, pointer/void hoisting, field-name collisions); R1, R1b, R5, R6, R8, R10–R12 and this plan were
  tightened to close each one, and each counterexample becomes a `diag/` or `run/` case.
- **Size growth** → the struct holds every local, not only the live ones; acceptable in v1 (cost is visible in the
  type), liveness packing is v1.1.
- **Effects of `moveNext` mis-attributed** → a `diag/` case where a pure caller iterates a `uses alloc` generator.

## Coverage check
R1–R3 parser + semantics; R4 lowering; R5–R8, R10, R11 semantics diagnostics; R9 effects; R12–R13 lowering + run
cases; R14 tests. No uncovered requirement.
