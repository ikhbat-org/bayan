# 030 — Tasks
Status: building (owner D1–D3, 2026-12-08)
Release: unscheduled
Sources: ./030-plan.md
Plan: ./030-plan.md

Branch `feat/030-generators` off `dev`. Source, tests, expected files and the bootstrap regen in separate commits.
Run only the touched selectors locally; the full suite goes to wp1.

Neon's estimate (2026-12-07): T1–T8 is 2–3 days for one agent. **Today:** T2–T6 with the core `run/`/`diag/`
cases. **Second pass:** T1 spec text, T7 property test, T8 regen + full suite.

- [x] T1 Spec text: §7.4 Generators block, §2.4, §9.4, §3.15, revision 0028, OQ8 answered, STATUS row — files:
  `docs/bayan-spec.md`, `docs/revisions/0029-generators.md` (0028 was taken), `docs/specs/023-spec-catch-up/023-spec.md`,
  `docs/STATUS.md` — covers: R1–R13 — done when: the spec states every R with its codes.
- [x] T2 Parser: `yield e` statement, bare `yield` diagnostic — files: `src/parser/*` — covers: R3 — done when: a
  `parse/` golden for both and a `diag/` case for bare `yield`.
- [x] T3 Semantics: generator detection, `Seq<T>` return type, state struct + `IEnumerator` conformance — files:
  `src/semantics/typeresolve.byn`, `binder*.byn`, `builtins.byn` — covers: R1, R2, R13 — done when: `for n in
  evens(10)` binds and type-checks; `diag/` cases for `Seq<T>` outside a generator return and `yield` in a non-`Seq`
  function.
- [x] T4 Semantics: restrictions — covers: R1b, R4, R5, R6, R7, R8, R10, R11 — done when: one `diag/` case per new
  code (generic or method generator; return e; ref or may-borrow parameter; may-borrow local, pattern binding, `for`
  iterable or capturing lambda across yield; droppable local; unique/droppable/may-borrow T; yield in lambda,
  `if never`, scope, shield, provide/context; any `defer` form or `using`; fails clause, `fail`, `try`, `for try`,
  partial `catch`; direct and mutual recursion), each `diag/` program in `030-neon-counterexamples.md` among them.
- [x] T5 Effects — files: `src/semantics/effects.byn` — covers: R9 — done when: a `diag/` case (pure caller over a
  `uses alloc` generator), a `diag/` case for an effectful generator passed to `where S : IEnumerator` (R1), and
  a run case for a `uses console` generator.
- [x] T6 Lowering (plan "Lowering details"): call → synthesized constructor; `moveNext` with hoisted locals/temps, state dispatch, yield,
  end — files: `src/emitter/lower*.byn` (+ `cprint/` only if needed) — covers: R4, R12, R13 — done when: run cases
  `generator-evens`, `-early-return`, `-nested-loops`, `-switch`, `-empty`, `-after-end` (`moveNext` false twice,
  `current` panics before the first step, per R12), `-two-instances`, `-generic` (pure generator through `where S : IEnumerator`), `-over-generator` (yield inside a `for`
  over another generator), `-lambda-inside` pass, and `--emit-c` of one case shows no C local inside the body.
- [x] T7 Property test: generator vs hand-written struct, seeded inputs — covers: R14 — done when: it passes and
  fails when T6's resume label is moved after the state store (break-test).
- [ ] T8 Bootstrap regen + full suite on wp1 + `laws-check.js --run` — done when: all green.
