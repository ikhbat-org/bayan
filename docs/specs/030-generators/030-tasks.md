# 030 — Tasks
Plan: ./030-plan.md

Branch `feat/030-generators` off `dev`. Source, tests, expected files and the bootstrap regen in separate commits.
Run only the touched selectors locally; the full suite goes to wp1.

Neon's estimate (2026-12-07): T1–T8 is 2–3 days for one agent. **Today:** T2–T6 with the core `run/`/`diag/`
cases. **Second pass:** T1 spec text, T7 property test, T8 regen + full suite.

- [ ] T1 Spec text: §7.4 Generators block, §2.4, §9.4, §3.15, revision 0028, OQ8 answered, STATUS row — files:
  `docs/bayan-spec.md`, `docs/revisions/0028-generators.md`, `docs/specs/023-spec-catch-up/023-spec.md`,
  `docs/STATUS.md` — covers: R1–R13 — done when: the spec states every R with its codes.
- [ ] T2 Parser: `yield e` statement, bare `yield` diagnostic — files: `src/parser/*` — covers: R3 — done when: a
  `parse/` golden for both and a `diag/` case for bare `yield`.
- [ ] T3 Semantics: generator detection, `Seq<T>` return type, state struct + `IEnumerator` conformance — files:
  `src/semantics/typeresolve.byn`, `binder*.byn`, `builtins.byn` — covers: R1, R2, R13 — done when: `for n in
  evens(10)` binds and type-checks; `diag/` cases for `Seq<T>` outside a generator return and `yield` in a non-`Seq`
  function.
- [ ] T4 Semantics: restrictions — covers: R4, R5, R6, R7, R8, R10, R11 — done when: one `diag/` case per new code
  (return e; ref/borrow parameter; borrow local across yield; droppable local; unique/droppable T; yield in lambda,
  defer, using, scope, shield, provide/context; defer in a generator; fails clause / try escaping; self-recursive).
- [ ] T5 Effects — files: `src/semantics/effects.byn` — covers: R9 — done when: a `diag/` case (pure caller over a
  `uses alloc` generator), a `diag/` case for an effectful generator passed to `where S : IEnumerator` (R1), and
  a run case for a `uses console` generator.
- [ ] T6 Lowering: call → struct literal; synthesized `moveNext` with hoisted locals/temps, state dispatch, yield,
  end — files: `src/emitter/lower*.byn` (+ `cprint/` only if needed) — covers: R4, R12, R13 — done when: run cases
  `generator-evens`, `-early-return`, `-nested-loops`, `-switch`, `-empty`, `-after-end` (`moveNext` false twice,
  `current` panics before the first step, per R12), `-two-instances`, `-generic` (`where S : IEnumerator`), `-over-generator` (yield inside a `for`
  over another generator), `-lambda-inside` pass, and `--emit-c` of one case shows no C local inside the body.
- [ ] T7 Property test: generator vs hand-written struct, seeded inputs — covers: R14 — done when: it passes and
  fails when T6's resume label is moved after the state store (break-test).
- [ ] T8 Bootstrap regen + full suite on wp1 + `laws-check.js --run` — done when: all green.
