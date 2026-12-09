# Plan 023: property/fuzz oracle for region/borrow analysis

Status: approved (owner adopted Neon process change #7 on 2026-11-29: a property/fuzz generator for region/borrow analysis before more review loops, then sabk). Tier: Standard. Branch: `feat/region-fuzz-oracle`.
Release: unscheduled
Sources: Neon (gw-think) design, 2026-11-30, from `tmp/fuzz-oracle/context.md`; its 20 ranked lines are summarized here.

## Why
Review loops on `src/semantics/region.byn` and `region2.byn` keep finding HIGHs. The only tests are golden `diag/` cases (recorded from the C# at `csharp-final`) and test blocks. A generator with oracles that need no reference implementation finds what reviews miss.

## Decisions (from Neon's design)
- **No static reference checker** now: re-implementing the flow-sensitive heuristics drifts into oracle false positives. Revisit a narrow one (region-depth escapes only) only if the ASan step cannot see arena use-after-free.
- **No differential run against `csharp-final`**: syntax drift; low yield.
- Oracles: (a) exact metamorphic relations — alpha-renaming, top-level declaration order shuffle, swapping statements with disjoint locals, wrapping a self-contained statement in a block — keep the normalized `(function, code)` multiset identical; (b) directional relations — adding dead code or an unreachable branch never drops an existing error; a post-mutation read of a live borrow never drops the error; outlining a non-recursive block into a helper never accepts what the inlined form rejects; (c) dynamic: a program the analysis accepts, emitted to C and run under `-fsanitize=address,undefined`, never reports use-after-free or a dangling read.
- Generator: typed ASTs over a small fixed universe, built from a scope table by type and mutability; only constructs that already appear in `tests/cases/diag/` borrow/region cases; bounded loops (0–3 trips), length-checked indexing; 2–4 functions, 1–2 structs, nesting ≤3, 3–6 locals and 8–20 statements per function. Generics, `dyn ref`, lambdas, unions and `errdefer` wait until the core runs clean.
- Determinism: one 64-bit seed (SplitMix64), per-case sub-seeds; the seed is printed on every failure.
- Speed: 50–100 cases per module (name-prefixed), one compiler run per batch; bisect a failing batch.
- Reduction: AST-level ddmin before printing; reduced cases are renamed canonically so they can go into `tests/cases/diag/` as regressions.
- CI: a compiler-only metamorphic job (seconds) and a batched ASan job; both seeded.

## Steps (one commit series each, merged to dev after each passes)
1. **Generator** (done 2026-11-30) — `tools/fuzz/region-gen.byn`: `--seed`, `--count`, `--out <dir>`; writes `.byn` programs. Done when 1,000 generated cases from a fixed seed check with no diagnostic outside the region/borrow codes, the same seed gives byte-identical output, and test blocks cover the PRNG and each construct.
2. **Metamorphic runner** (done 2026-11-30) — `tools/fuzz/region-meta.byn`: applies the relations above, compares normalized diagnostics, prints seed + relation on divergence. Done when it runs ≥1,000 cases per batch in under a minute on mb1 and a planted bug (one break in `region.byn`) is caught.
3. **ASan harness + reduction** (done 2026-11-30) — compiles accepted cases into one `main()`, runs under ASan/UBSan; adds `ASAN_POISON_MEMORY_REGION` on arena reset in a debug runtime build if arenas do not free; AST ddmin on failures. Done when a planted soundness break is caught and reduced to ≤20 lines.
4. Findings → `work/todo.md` or fix branches; reduced cases → `diag/` with expected output from the fixed compiler.
5. **Task escapes** (spec 027) — `--tasks` on `region-gen.byn` and `region-meta.byn` adds one to three task functions per case. Each spawns tasks in a `scope` and lets one escape through a return, an assignment, a tuple, a struct field, a list or a send over a `Channel<Task<i32>>` opened outside the scope, among join, binding and nested-scope statements that escape nothing. The flag is off by default, and without it the output is byte-identical to step 3. Seven relations cover the task code. Three must keep every original error: `nullguard` (a conditional `t = null`), `loopwrap` (the escape inside a loop) and `chanwrap` (a storing escape becomes a send over a `Channel<Task<i32>>` opened outside the scope, directly or through a sender shared outside or inside the scope, and its BYN3002 must stay unless the function's `open` is refused with BYN3217; no other code in the function counts). `rebind` (the task taken through a `switch move` arm binding) must give the same errors; `is { } x` and `for` loop variables bind a borrow, so escaping one gives BYN2780/BYN2783 on any compiler, and they appear only in statements that escape nothing. Three must add no BYN3002 or BYN3003: `refnoise` (a `ref` call that escapes nothing), `innerscope` (a nested scope that joins its own task) and `panicret` (an early `return panic(...)`, no new BYN3003). `all --tasks` groups divergences by relation and by the codes lost or gained, and `--findings <dir>` reduces one case per group with ddmin. Run one relation with `BAYAN_EXE=<bayan> bayan run tools/fuzz/region-meta.byn -- --seed 7 --count 1000 --tasks --relation nullguard`, or every relation with `--relation all --findings <dir>`. Done when 1,000 `--tasks` cases type-check and are deterministic, a bug planted for nullguard, rebind, refnoise and chanwrap is caught, a 1,000-case batch of one relation runs in under two minutes, and `region-gen-check.sh --tasks` passes.

## Risks
- Generated programs that fail type-checking waste batches: step 1's done-when forbids it.
- Arena memory not returned to the allocator hides use-after-free from stock ASan: step 3 checks and poisons.
- New tools are Bayān programs in `tools/<area>/` per the scripts rule; no new dependencies.
