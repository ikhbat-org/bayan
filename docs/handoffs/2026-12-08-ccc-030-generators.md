# Handoff to a cloud session (ccc): spec 030 generators (`yield` iterators), v1, T1–T8
Status: open
Release: unscheduled
Sources: docs/specs/030-generators/030-spec.md (R1–R14, Decisions D1–D3), 030-plan.md, 030-tasks.md,
030-neon-counterexamples.md

Written 2026-12-08 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/030-generators`, cut from `dev` at the commit that adds this file. The owner decided D1 (`Seq<T>`), D2 (build now)
and D3 (no fallible generators in v1). Spec 027 (fibers) runs on other branches and is **not** on `dev`: generators
here must not use `suspend`, `scope` or `spawn` (R9: v1 tests use `console` and `alloc`). Read `AGENTS.md` first, then
the four files under *Sources* (whole), then spec §7.4 (`for`, `IEnumerator`, `moveNext`/`current`) and §9.4.

The main session cannot see your screen. It only reads what you push to this branch. Push early and often.

## Outcome wanted, in order

Build in this order (030-tasks.md marks T2–T6 as the first pass):

1. **T2** parser: `yield e` statement and the bare-`yield` diagnostic.
2. **T3** semantics: generator detection, `Seq<T>` return type, the state struct, `IEnumerator` conformance for pure
   generators only (R1).
3. **T4** restrictions: one `diag/` case per new code, every `diag/` program in `030-neon-counterexamples.md` among them.
4. **T5** effects (R9): the two `diag/` cases and the `uses console` run case.
5. **T6** lowering: synthesized constructor, hoisted locals and temps, state dispatch; the ten run cases the task
   names, and `--emit-c` showing no C local for a hoisted body local. Avoid the traps in the counterexamples file's
   *Lowering traps* section.
6. **T7** property test (generator vs hand-written struct, seeded), with its break test.
7. **T1** spec text: §7.4 Generators block and the other sections the task lists, revision
   `docs/revisions/0028-generators.md` (check the next free revision number first and use it), spec 023 OQ8 answered,
   `docs/STATUS.md` row.
8. **T8** bootstrap regen (below) and `laws-check` if it runs in your session. The main session runs the full suite on
   wp1 and the Windows/macOS cases.

Tick each task in `030-tasks.md` as it lands.

## Protocol

1. **First push within 15 minutes:** a `docs: ccc started` commit touching *Status* below;
   `git push origin feat/030-generators`.
2. **After each task:** commit, update *Status* (done/blocked, what ran and its counts, the break test), push.
3. **Blocked or a spec gap:** write it under *Questions* (the most conservative option you took meanwhile), push, go on.
   Nobody is watching live. Do not invent behaviour the spec does not state; when the spec is silent, reject the
   program with a diagnostic rather than accept it (v1 is the narrow cut).
4. **Finished:** last line of *Status* is `DONE <short sha>`; push. The main session runs macOS/Windows and the full
   suite, reviews and merges the branch. No PR, no merge, no other branch.
5. Follow-up messages from the main session may arrive in this conversation; treat them as instructions from the same
   owner-run session that wrote this file.

## Rules

- Commits: Conventional prefixes, no AI attribution lines, no `Co-Authored-By`.
- **Compiler source, case sources and expected files in separate commits.** Expected files come from `BAYAN_UPDATE=1`,
  never typed. Install `scripts/ci/pre-commit.sh` as `.git/hooks/pre-commit` (a two-line wrapper that `cd`s to the top
  of the work tree and runs it); check with `bash scripts/ci/freeze-check.sh` before each push.
- New diagnostic codes: semantics 2000–3999, effects 6000–6999, parser 1000–1999; take the next free code in each range
  (grep `src/` and `docs/diagnostics/`), and generate the `docs/diagnostics/` pages the way existing codes do.
- Changes under `src/` shift the emitted C: regenerate `bootstrap/bayan.c` in its own commit at the end of each task
  that touched `src/` (`$BAYAN_EXE build --emit-c --mode safe --package src src/driver > bootstrap/bayan.c`, then
  `cp runtime/bayan-rt.h runtime/bayan-rt.c bootstrap/`; check with `bash scripts/ci/bootstrap-check.sh`), and add the
  new `run/` cases' lines to `tests/cases/emit/run-c.sha256` the way that file's existing lines were made.
- No test is weakened, skipped or given a longer timeout. A changed expected file outside your new cases is a
  *Question*, not an update.
- No `in` parameter modifier in new code (spec §10). Bayān examples are type-first with no `fn` keyword.
- **Scope (yours):** `src/parser/`, `src/semantics/`, `src/emitter/` (lowering and `cprint/` only as T6 needs),
  `src/driver/` only for a test registration line, new `tests/cases/{parse,diag,run}/generator-*` cases,
  `tests/cases/emit/run-c.sha256`, `bootstrap/` (regen only), `docs/bayan-spec.md`, the new revision,
  `docs/specs/023-spec-catch-up/023-spec.md` (OQ8 line), `docs/STATUS.md` (030 row), `docs/diagnostics/` (generated
  pages), `030-tasks.md` ticks, this file, one entry in `docs/bayan-progress-log.md`.
- **Not yours:** `runtime/`, `lib/`, `scripts/release/`, `docs/laws/` (a law candidate is a *Question*), anything 027.
- Never force-push, delete a branch, or push to `dev`/`main`. Main thread only: no subagents.

## How to build and test

1. `bash scripts/bootstrap-build.sh --out tmp/ccc` builds `tmp/ccc/bayan-stage1`; `export BAYAN_EXE=$PWD/tmp/ccc/bayan-stage1`.
   Rebuild the compiler from `src/` after each source change (the way `scripts/test.sh` builds it).
2. Run only what you touch: `--only 'parse/generator-'`, `--only 'diag/generator-'`, `--only 'run/generator-'`,
   `--only 'emit/'`, and the test blocks of the packages you changed (`$BAYAN_EXE test --package src src/semantics`,
   likewise parser and emitter). Before `DONE`, also `--only 'parse/'`, `--only 'diag/'` and `--only 'run/'` whole:
   generator detection must not move any existing verdict.
3. Break tests (record each in *Status*, restore with `git checkout --`): T2 (drop the `yield` parse arm → its parse
   case fails), T4 (drop each new check → its diag case fails; at least the R6 span case, the R8 `defer panicking`
   case and the R11 mutual-recursion case), T5 (let an effectful generator conform to `IEnumerator` → its diag case
   fails), T6 (store the state after the resume label → `generator-nested-loops` fails), T7 (as the task says).
4. You run Linux only. List every macOS/Windows check as "not run here".

## Status

- 2026-12-08 brief written; waiting for the session to start.
- 2026-12-08 ccc started (Linux cloud session); reading sources, building stage1.
- Baseline (stage1 at the brief's commit, Linux): `parse/` 932 passed, 3 failed before any change
  (`parse/SelfhostParserTests/StatementSpansMatchTheCSharpParser`, `-2`, `-3`); not mine, left alone.
- **T2 done** (afa23dd48, adba6e079, 86ef9492c). `yield e` is a simple statement (`YieldStmt`, postfix `if`/`unless`
  allowed); bare `yield` is BYN1087 (help names `Fiber.yieldNow()`); semantics reports BYN2022 for `yield` until T3.
  Cases `parse/generator-yield`, `diag/generator-bare-yield`. Ran: `parse/` 933 passed + the 3 baseline failures;
  `src/parser` test blocks 68 passed. Break test: parse arm removed → `parse/generator-yield` fails (`Yield i` vs
  `Expr <error>`); restored. Outside the parser I touched `src/driver/features.byn` (one `YieldStmt` arm, exhaustive
  switch) and `src/driver/goldenprograms.byn` (BYN1087 joins the post-C# codes `CodesMatchDiagnosticCodes` skips),
  `src/driver/diagdocs.byn` (generated). Codes: BYN1087 (1086 is 027's, 1088 is plan); semantics will use BYN2837+
  (2834–2836 are plan), effects BYN6016+ (6014 plan, 6015 expected for 027).
- **T3 done** (e737e195a source, e76d5000a docs, 64536b8c7/e051dd02f cases, bootstrap regen for T2+T3 after them).
  `Seq<T>` return + a `yield` makes a generator: a compiler-made struct `Seq__f` (fields `state`, `ready`, `item`,
  `p_<param>`), synthesized `moveNext(ref this)`/`current`, `IEnumerator` conformance only without `uses` (R1);
  displayed `Seq<i32> (from f)`. `for n in evens(10)` binds. Codes BYN2837–BYN2849 with docs pages; T3 reports 2837
  (Seq elsewhere), 2838 (no yield), 2839 (yield outside, fix-it to the return type), 2840 (generic/method), 2841
  (`return e`), 2846 (yield in lambda/`if never`/provide/scope/shield), 2847 (any defer form, `using`), 2848 (fails
  clause). 14 `diag/generator-*` cases. Ran: `diag/` 1034 passed and `run/` 428 passed + 3 pending before the new
  cases (no existing verdict moved); `src/semantics` blocks 445 passed (the code-table tests skip the 030 codes like
  BYN2833; four new helps were reworded to start with a verb); `bootstrap-check.sh` OK. Break test: n/a for T3
  (the brief names none); each new case fails without its report by construction.
- **T4 done** (b5f657e3e source, 6e5fda4db docs, 90d136f60/fd33e1005 cases, bootstrap regen after them).
  `checkGenerators` runs after `bindAll`: R5 (`ref`/`out`, may-borrow params → 2842; `rest` is a span, so 2842 too),
  R7 (droppable param/local/spill/iterable → 2844; item type that may borrow or drops → 2845), R6 (may-borrow local,
  pattern binding or lambda with a `yield` later in its innermost scope, and a may-borrow `for` iterable whose body
  yields → 2843), R10 (`fail`/`try`/`for try`/partial `catch` → 2848 in place of BYN2604, whose help suggested a
  `fails` clause), R11 (containment graph over locals and expression types → 2849 on each generator of a cycle).
  21 new `diag/generator-*` cases (35 total), Neon #2–#8 among them. Ran: `diag/` 1064 passed, `run/` 428 passed + 3
  pending, `src/semantics` blocks 445 passed, `diagnostic-codes.test.sh` ok (375 codes), `bootstrap-check.sh` OK.
  Break test: the span-iterable check, the `defer` report and `checkGeneratorCycles` dropped → 6 cases fail
  (`slice-iterable`, `defer`, `defer-panicking`, `defer-panicking-block`, `direct-recursion`, `mutual-recursion`);
  restored, 35 pass.
- **T5 done** (cc480c6dd source, 91064970a docs, 6f8e42d19 + its expected commit, bootstrap regen 21c9a7c32).
  `effects.byn`: a generator never infers (its `uses` clause, or pure); a call to it is pure; its `moveNext` takes
  its `uses` (so the `for` is charged), `current` is pure. BYN6016 replaces BYN2807 (whose help said to add `:
  IEnumerator`) when an effectful generator meets `where S : IEnumerator`. Cases `diag/generator-effects-pure-caller`
  (public pure fn over a `uses alloc` generator → BYN6002 at the `for`), `-effects-undeclared` (generator printing
  without `uses` → BYN6002), `-effectful-enumerator` (Neon #1 → BYN6016). The `uses console` run case comes with T6
  (it needs the lowering). Ran: `diag/` 1067 passed, `run/` 428 passed + 3 pending, `src/semantics` 445 passed,
  `diagnostic-codes.test.sh` ok (376), `bootstrap-check.sh` OK (rerun in a clean worktree: the first run read my
  uncommitted T6 files). Break test: every generator made pure → `diag/generator-effectful-enumerator` fails;
  restored, 38 pass.
- **T6 done** (d7d2b44e6 source, c991eef21 cases, ff5edf51c expected + `run-c.sha256`, bootstrap regen df70d48ae).
  `src/emitter/lowergen.byn`: a generator lowers to three functions. `moveNext` is a jump table on `state` (0 = start,
  k = after the k-th `yield`, -1 = ended) followed by the body, whose locals are hoisted into `l<n>_<name>` fields of
  `Seq__f` (cprint reads them through `self` and declares no C local for them); `yield e` stores the item, sets
  `ready`, stores `state = k`, returns `true`, then places label `resume<k>`. The end of the body and a bare `return` set
  `state = -1` and return `false`. `current` panics before the first item. The call builds the struct (state 0,
  copied parameters). `state` is now `i64`. 11 `run/generator-*` cases (evens, early return, nested loops, switch,
  empty, read after the end → panic, two instances, generic item consumer, generator over a generator, lambda inside,
  `uses console` from T5). Ran: `run/` 439 passed + 3 pending, `diag/` 1067 passed, `src/emitter` blocks 557 passed,
  `src/semantics` 445 passed, `bootstrap-check.sh` OK (clean worktree). Break test: `state = k` moved after the resume
  label → 10 of 11 fail (`nested-loops` and 8 others time out spinning, `after-end` fails); restored, 11 pass.
- **T7 done** (0e9043f3a case, d10fd9330 expected + `run-c.sha256`; no `src/` change, so no bootstrap regen).
  `run/generator-property`: four generators (`stepped`, `pairs` with nested loops, `takeUntil` with an early
  `return`, `classify` with two yields in one `switch` arm) against hand-written `moveNext`/`current` structs over
  200 seeded trials; each pair is stepped side by side, checked to keep returning `false` after its end, and a copy
  taken after a seeded number of items must yield the same rest. Output `200 trials, 6762 items, 0 failures`. Ran:
  `run/generator-` 12 passed, `emit/` 1 passed. Break test: T6's `state = k` store moved after the resume label → the
  case fails (`stepped differs: trial 0, item 1`); restored, 12 pass.
- **T1 done** (spec commit before the `030-tasks.md` ticks): §2.4 (`yield` vs `Fiber.yieldNow()`), §3.15 (which
  generators conform to `IEnumerator`), §7.4 **Generators** block (R1–R13 with codes), §9.4 rule 10 (borrow across
  `yield`, BYN2843); revision `docs/revisions/0029-generators.md` (0028 is taken by the 2026-12-04 approvals) with its
  README row; spec 023 OQ8 marked answered; `docs/STATUS.md` `yield` row `spec-only` → `built`. T1–T7 ticked in
  `030-tasks.md`; T8 left open for the wp1 full suite.
- **T8** (Linux, here): no `src/` change since the T6 regen; `bootstrap-check.sh` OK at HEAD in a clean worktree.
  Whole selectors: `parse/` 933 passed + the 3 baseline failures (unchanged), `diag/` 1067 passed, `run/` 440 passed
  + 3 pending, `diagnostic-codes.test.sh` ok (376 codes, 376 docs). Progress-log entry added.
  Not run here: the wp1 full suite (`bash scripts/test.sh`), every Windows and macOS check, `laws-check.js --run`
  (not in this checkout), mutation runs.
- DONE 18e88d4e9

## Questions

- Q1 (conservative option taken): a user type named `Seq` next to a generator. `Seq<T>` is read as the generator
  return type only in a function whose body yields; elsewhere a user `Seq` resolves as usual (checked by hand: a user
  `struct Seq<T>` and a generator live side by side). Not covered by a case;
  the spec is silent.
- Q2: debug printing (`{g}` of a generator value) shows the compiler-made fields (`state`, `ready`, `item`,
  `l<n>_<name>`). The spec does not say what a generator value prints as; left as is, no case pins it.
