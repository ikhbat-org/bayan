# 031 — Tasks
Status: building
Release: unscheduled
Sources: ./031-plan.md
Plan: ./031-plan.md

Branch `feat/031-comptime-if-target` off `dev`. Source, test inputs, expected files, docs and the bootstrap regen in
separate commits. Run only the touched selectors locally; the full suite goes to wp1.

- [x] T1 Docs: spec `Status: approved`, this plan and tasks — files: `docs/specs/031-comptime-if-target/` — covers:
  — — done when: committed before any source change.
- [ ] T2 `Os`/`Arch` builtin enums — files: `src/semantics/builtins.byn`, `typeresolve.byn`, `express.byn` — covers:
  R19 — done when: a `run/` case uses `Os.values`, `Os.count`, a `Map<Os, …>` key, `switch` over both, and
  interpolation shows `macos`.
- [ ] T3 `Target.os`/`Target.arch` typed; host macros as enum values — files: `src/semantics/express2.byn`,
  `src/emitter/cprint/expr.byn`, `runtime/bayan-rt.h`, `src/driver/runtime.byn` — covers: R20, R22 — done when:
  `run/target-host` prints the host's names, `switch Target.os` must be exhaustive (`diag/` case),
  `Target.os is .macOS` is the unknown-member error (`diag/` case), and `--target` builds bind constants.
- [ ] T4 D2 `TargetIsNotString` with its three fix shapes, warning with string coercion (step 1) — files:
  `src/semantics/*`, `codes.byn` — covers: R21 — done when: a `diag/` case per D2 form, `bayan fix` applies them.
- [ ] T5 Landing step 1: seed regen — files: `bootstrap/bayan.c`, `bootstrap/bayan-rt.h` — covers: R23 — done when:
  the regenerated seed builds `src/driver`.
- [ ] T6 Landing step 2: `bayan fix` over *Migration*, D2 an error, seed regen — files: the *Migration* list — covers:
  R21, R23 — done when: `grep 'Target\.\(os\|arch\) [!=]= "'` over `src lib tests` is empty and the seed builds.
- [ ] T7 Parser: statement and item forms of `comptime if`, D7 refusals — files: `src/parser/*` — covers: R1, R2,
  R17 — done when: a `parse/` case for both forms, a `diag/` case per refused placement.
- [ ] T8 Conditions and sets: D1, D5 — files: `src/parser/comptime.byn` — covers: R3, R4 — done when: `diag/` cases
  for D1 (each operand kind, `==` with fix) and D5 (empty and excluded-by-outer branches).
- [ ] T9 Checking and flow of every branch — files: `src/semantics/binder*.byn` — covers: R5, R8, R10 — done when:
  a non-taken branch's type error is reported on every target; missing-return through a non-covering chain is the
  existing error; an effect used only in a non-taken branch is required.
- [ ] T10 Emission and target resolution, D8 — files: `src/emitter/lowerstmt.byn`, `lower.byn`,
  `cprint/program.byn`, `src/semantics/compile.byn` — covers: R11, R12, R13 — done when: `run/` cases for both forms,
  `else if`/`else`, nesting, `or` patterns, a non-taken branch naming an extern absent on the host; `--emit-c`
  per `--target` shows no foreign literal, prototype or link line.
- [ ] T11 Availability and namesakes: D3, D4, `public` — files: `src/semantics/declare.byn`, `binder2.byn` — covers:
  R6, R7 — done when: `diag/` cases for D3 (use and `public`), D4, overlapping namesakes; a `run/` case with
  namesakes in disjoint branches.
- [ ] T12 `@link` in a branch: D6, D9 and its fix — files: `src/parser/comptime.byn`, `src/semantics/compile.byn` —
  covers: R9, R15 — done when: `diag/` cases for D6 and D9; `bayan format` removes the redundant `os:`.
- [ ] T13 `bayan test`: tests in a non-taken branch counted as skipped — files: `src/driver/test.byn` — covers: R14 —
  done when: a `cli/` or `run/` case shows the skip in the count and in `results.json`.
- [ ] T14 Formatter: chain formatting and condition restyle — files: `src/driver/format.byn` — covers: R15 — done
  when: `style/` cases for the chain.
- [ ] T15 LSP: inactive-branch token, D2/D9 quick fixes, completion after `Target.os is .` — files:
  `editors/language-server/src/` — covers: R16 — done when: a recorded session per feature.
- [ ] T16 Docs: §12.4 and §18 text, `BYN*.md` per code, diagdocs regen, laws L1–L4 proposed, changelog, progress log —
  covers: R18, R19 (spec text) — done when: `scripts/docs/check.sh` passes.
