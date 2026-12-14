# 031 — Plan
Status: draft
Release: unscheduled
Sources: ./031-spec.md
Spec: ./031-spec.md

## Approach

Two halves, landed in the order R23 names.

**Typed target (R19–R23).** `Os` and `Arch` are builtin-module enums, declared from source text the way
`ChildStream` and `WorkerCount` are (`src/semantics/builtins.byn` `t9Enum`), and resolved by name after user types
(`src/semantics/typeresolve.byn`, `src/semantics/express.byn` name lookup). `Target.os`/`Target.arch`
(`src/semantics/express2.byn`, `bKind == .target`) bind to an enum case literal under `--target` and to a
`BHostTarget` of the enum type without it; the emitter writes `((byn_builtin_Os)BYN_HOST_OS)`, and the runtime
macros (`runtime/bayan-rt.h`, `src/driver/runtime.byn`) expand to the case ordinal, or to an undeclared name on a C
compiler with no Bayān target (R22, Q1371). A string use of the enum (R21) is D2 with the spec's fixes; in landing
step 1 it is a warning and the operand is bound as `$"{Target.os}"`, so the old string code still builds. Step 2
runs `bayan fix` over *Migration*, regenerates the seed, and makes D2 an error.

**`comptime if` (R1–R18).** Target sets are 7-bit masks over the §21 universe (bit order: `linux-x64`,
`linux-arm64`, `macos-x64`, `macos-arm64`, `windows-x64`, `windows-arm64`, `wasm32`), computed in the parser from
the condition text alone (R4): one function, `parser.comptimeSet`, that the parser, `bayan format` and the checker
share. The parser keeps a stack of enclosing sets while it parses, so each branch's own set (condition ∩ enclosing −
earlier branches) is known where it is parsed; D1, D5, D6, D7 and D9 are reported there.

- *Statement form*: an `IfStmt` with `targets` ≥ 0 (its branch set); `else if` arms are `IfStmt`s with their own set.
  The binder binds it as a runtime `if` (the condition is an ordinary `Os`/`Arch` boolean after R20), so R5, R8 and
  R10 need no new pass. Lowering (`src/emitter/lowerstmt.byn`) emits only the arm whose set holds the build target,
  as a plain block, and drops the condition (R11).
- *Item form*: the chain is flattened into `CompilationUnit.members`, each declaration recorded in
  `CompilationUnit.targetSets` (declaration start offset → set). Every declaration is then declared and checked as
  any other (R5). Declaring (`src/semantics/declare.byn`, `binder2.byn` duplicate checks) accepts namesakes with
  disjoint sets (R6) and checks D4; a use site's set (declaration set ∩ statement-branch sets, tracked in `Ctx`)
  must lie in the used declaration's set (D3, R7). Emission skips declarations outside the build target; namesakes
  share one C name, so a call reaches whichever is emitted. `@link` entries of an `extern c` block outside the
  target are not added to `c.cLinks` (R9).
- *Build target* (R12): `c.target`, else the compiler's own target (`targetHost()`); D8 when neither exists and the
  program has a chain.

## Changes by area

- **Spec text** — `docs/bayan-spec.md` §12.4 (statement and item forms, `Os`/`Arch`), §18 `@link(os:)` in a branch.
- **Parser** — `src/parser/nodes.byn` (`IfStmt.targets`, `CompilationUnit.targetSets`), `src/parser/stmts.byn`
  (statement form), `src/parser/decls.byn`/`parser.byn` (item form), new `src/parser/comptime.byn` (sets, D1, D5,
  D6, D7, D9), `src/parser/codes.byn` (codes), `src/parser/dump*.byn` (AST dump).
- **Semantics** — `src/semantics/builtins.byn`, `typeresolve.byn`, `express.byn`, `express2.byn` (R19, R20);
  `bound.byn`/`binder*.byn` (D2 and its coercion, R21); `declare.byn`, `binder2.byn`, `compile.byn` (R6, R7, D3, D4,
  `@link` filtering); `codes.byn` (codes and messages).
- **Emitter** — `src/emitter/cprint/expr.byn` (host macros as enum values), `src/emitter/lowerstmt.byn` (taken arm
  only), `src/emitter/lower.byn`/`cprint/program.byn` (skip declarations outside the target).
- **Runtime** — `runtime/bayan-rt.h`, `src/driver/runtime.byn`, `bootstrap/bayan-rt.h` (R22).
- **Driver** — `src/driver/test.byn` (R14 skipped tests), `src/driver/format.byn` (R15 via the parser's D9 fix),
  `src/driver/fix.byn` (D2 fixes).
- **Migration** — the files the spec lists, by `bayan fix` (R21, R23).
- **Docs** — `docs/diagnostics/BYN*.md` per new code, `src/driver/diagdocs.byn` regen, `CHANGELOG.md`, laws
  L1–L4 as `docs/laws/0xx-*.md` `status: proposed`.

## Risks

- The seed (`bootstrap/bayan.c`) has string `Target.os`; step 1 must build with it and build itself (R23).
- Namesakes sharing a C name depends on mangling being a function of name and signature; an overload suffix would
  break it (then the emitter picks the in-target namesake explicitly).
- Every exhaustive `switch` over the AST unions must learn the new fields only, not new variants: the plan adds no
  `Decl` or `Stmt` variant for this reason.
- LSP (R16) lives in `editors/language-server/`, a separate build; it may lag the compiler.

## Coverage check

| R | Task |
|---|---|
| R1, R2 | T7 |
| R3 | T8 |
| R4 | T8 |
| R5, R8, R10 | T9 |
| R6, R7 | T11 |
| R9 | T12 |
| R11, R12, R13 | T10 |
| R14 | T13 |
| R15 | T12, T14 |
| R16 | T15 |
| R17 | T7 (refusals keep their codes) |
| R18 | every task's cases |
| R19 | T2 |
| R20, R22 | T3 |
| R21 | T4 |
| R23 | T5, T6 |
