---
id: L022
title: Binder equivalence
status: retired
release: 0.1.0
sources: Q658
kind: property
scope: src/semantics/main.byn
proof: src/driver/golden.byn
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'typed/' && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases --only 'diag/'
timeout: 1800
enacted: 2026-11-01
amended: 2026-11-20
---

## Statement

For every typed and diag case in the freeze manifest, `bayan-check` (with `--types` for a typed case) prints the frozen expected output byte for byte; for a diag case that output is the rendered diagnostics. The frozen files are the C# compiler's output at the freeze (L043).

The pre-2026-11-20 statement's exit-code clause is dropped: the frozen typed and diag cases hold only the typed dump (`*.types`) and the rendered diagnostics (`*.diag`), and no expected exit code.

## Counterexample looks like
A program that parses without errors on which `bayan-check` and `bayan check` differ in one stderr line (a missing, extra or reordered diagnostic, or one whose code, location, message, label or help differs), on which `bayan-check --types` and `bayan types` differ in one line of the typed dump (a binding's kind, name, span or type, or a function's order), or on which either pair exits with different codes.

## Proof notes
`src/tests/SelfhostSemanticsEquivalenceLawTests.cs`, fact `BayanCheckEqualsTheCCheckerOnEveryCleanParse` tagged `[Trait("Law", "L022")]`. Three corpora: the diag cases (`Golden.Cases("diag")`) that parse without errors, every typed case (`Golden.Cases("typed")`), and the generator's 39 valid and 40 faulty seed programs (`SelfhostSemanticsGeneratorTests.Corpus(SelfhostSemanticsGenerator.Seeds)`, five fault kinds over eight seeds). Each program is copied alone to `tmp/l022/<corpus>/<NNNNN>/` (a single-file case as itself, a directory case as its whole directory with its `package.byn`, a generated program as `main.byn`), because a check reads the whole directory.

"Parses without errors" is decided by the C# parser: no error in `SyntaxTree.Diagnostics` of any `*.byn` under the program's directory, nor of any tree `Compilation.FromPath` loads (imports included), `package.byn` (the manifest) excepted; L017 makes it the Bayan parser's answer too. The exclusion is by any error in `SyntaxTree.Diagnostics`, not by code range: the parser also reports codes outside BYN1xxx (BYN8003 for a missing `because`, for one), and the binder reports some BYN1xxx codes (BYN1103). The diag cases outside the domain are listed by name in the test output, with their parse error codes, not dropped silently. The domain is pinned: the test asserts exactly 435 clean and 90 excluded diag cases (`PinnedClean`, `PinnedExcluded`), so a parser or corpus change that moves a case in or out fails until the pin is updated (Q658). It also asserts that every typed and generated program parses clean.

Each input is run in both modes, `bayan-check <path>` against `CliApp.Run(["check", path])` and `bayan-check --types <path>` against `CliApp.Run(["types", path])`. The comparison is stderr, stdout and exit code; stdout drops only the timed `◆ checked …` success line (CliApp.cs:447) on both sides. A failure names the input, its copy, the mode, the stream and the first differing line (`SelfhostSemanticsTests.AssertSameLines`). The self-hosted runs go through one POSIX shell per corpus, eight processes at a time, writing `NNNNN.<mode>.{out,err,exit}` under `tmp/l022/<corpus>-out/`. A .NET `Process.Start` per run would dominate the proof. Windows uses the same loop in managed code. The generated corpus is asserted to hold distinct programs, at least one valid program and every fault kind.

Measured on 2026-11-01: diag 435 of 525 cases parse clean and all 435 are compared in both modes. The other 90 hold a C# parse error (`SyntaxTree.Diagnostics`) and are outside the law. By code family of the numbering before 0.5.9 (each code is given by its number of today), printed by the test (a case with codes in two families counts under both; here none does): BYN1xxx (parser grammar) 78, BYN0xxx 1 (`csharp-name-declared`, BYN1044), BYN2xxx 1 (`ref-this-not-first`, BYN3115), BYN3xxx 1 (`requires-mixes-fields`, BYN7106), BYN5xxx 1 (`unknown-particle`, BYN5101), BYN6xxx 3 (`noalloc-removed` and `nosuspend-removed`, BYN6801; `context-block-input`, BYN6802), BYN7xxx 2 (`single-state-inline`, `single-state-local-alias`, BYN7801), BYN8xxx 3 (`missing-because`, `statement-attribute-because`, `because-json-expose`, BYN8003). The 12 outside BYN1xxx have no BYN1xxx code. The test also prints the per-code counts within BYN1xxx (BYN1000 through BYN1503). Typed 18 of 18, generated 79 of 79. No input is incomparable, so no known-gap list exists, and every in-domain input is compared (100%). Run time: 5.4 s of test time with the checker cached, 24 s when `bayan-check` is rebuilt first.

Note 2026-11-07: the pin now lives in `SelfhostSemanticsEquivalenceLawTests.PinnedClean`; the figures here are not re-measured.

Mutation 1 (widened conversion): `src/semantics/conversions.byn:110`, in `isWidening`, `return isUnsignedInteger(a) && isSignedInteger(t) && ab < tb` changed to `ab <= tb`, so `u64` widens implicitly to `i64`. `Law=L022` failed on `diag/bad-binary-operands.byn` (copy `tmp/l022/diag/00013/`), `check`, stderr line 1. Expected ``error BYN2404: `+` cannot be applied to `i64` and `u64` ``, actual ``error BYN2404: `+` cannot be applied to `bool` and `i32` `` (the first diagnostic disappeared).

Mutation 2 (dropped diagnostic): `src/semantics/ownership.byn:423`, the `t24Report(… for: .useAfterMove …)` call for a read after a move, commented out. `Law=L022` failed on `diag/move-narrowed-use-after.byn` (copy `tmp/l022/diag/00272/`), `check`, stderr line 1. Expected ``error BYN3203: `b` is used after it was moved``, actual an empty line.

Each file was copied to `tmp/l022-bt/<file>.orig` first and restored with `cp`. `cmp` was clean after each restore, and the rerun passed.

Enacted by the agent under the standing self-host authorization (2026-10-21; spec 010 T30), with T29's proof passing: `dotnet test -v q --filter "Law=L022"` 1 passed on 2026-11-01, 25 s test time (34 s wall, `bayan-check` rebuilt first).

Proof 2026-11-20 (spec 019 T31): the proof is the frozen typed and diag cases, each produced by `goldenTyped` or `goldenDiag` in src/driver/golden.byn (tagged L022) and compared with its frozen `.types` or `.diag`; one `bayan test` run per kind, so a selector that matches nothing exits 2 (`--only 'nomatch-xyz/'`: `bayan: no case name contains`). The check printed `18 passed · 0 test blocks, 18 golden cases` (typed) and `676 passed · 0 test blocks, 676 golden cases` (diag), the FREEZE.tsv counts. Broke it with mutation 1 above (src/semantics/conversions.byn:112, `ab < tb` to `ab <= tb`), driver rebuilt by stage 1: typed passed, diag failed `diag/bad-binary-operands`, ``expected line 1: error BYN2404: `+` cannot be applied to `i64` and `u64` ``, ``actual line 1: error BYN2404: `+` cannot be applied to `bool` and `i32` ``; the file was restored from HEAD.

## History
retired 2026-12-07: the C#/.NET oracle is gone since spec 019b; the frozen goldens it replayed (tests/cases typed/ and diag/) are gated by the ci.yml golden shards
