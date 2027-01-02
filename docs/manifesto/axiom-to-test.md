# Manifesto axioms and their tests

Each axiom of [bayan-manifesto.md](bayan-manifesto.md), mapped to golden cases under `tests/cases/` that exercise it.
`bash scripts/docs/manifesto-examples.sh` fails if a path below does not exist. A listed test covers part of an axiom,
not necessarily all of it; the manifesto's status lines say what is `partial` or `planned`.

## Axioms

| Axiom | What is exercised | Tests |
|---|---|---|
| I. Morphological predictability | `-ed` names, `bool` prefixes, `tryX`, `formatInto` | `tests/cases/diag/participle-changes-this.diag`, `tests/cases/diag/naming-grammar-participles.diag`, `tests/cases/diag/bool-without-prefix.diag`, `tests/cases/diag/try-wrong-return.diag`, `tests/cases/diag/mutates-without-ref-this.diag`, `tests/cases/run/try-prefix.byn`, `tests/cases/run/format-into-both-forms.byn` |
| II. State is a law | `states`, `becomes`, `become`, narrowing | `tests/cases/run/typestate-order.byn`, `tests/cases/diag/missing-become.diag`, `tests/cases/diag/become-undeclared.diag`, `tests/cases/diag/payload-not-in-state.diag`, `tests/cases/diag/state-switch-not-exhaustive.diag`, `tests/cases/diag/state-literal-needs-state.diag` |
| III. Explicit exception and purpose | `except`, `because` | `tests/cases/diag/except-not-pattern.diag`, `tests/cases/diag/except-in-case.diag`, `tests/cases/run/errors-except-narrowing.byn`, `tests/cases/diag/missing-because.diag`, `tests/cases/diag/because-unchecked.diag` |
| IV. The cadence of execution | newline termination, continuation lines | `tests/cases/diag/semicolon-input.diag`, `tests/cases/diag/unused-value.diag`, `tests/cases/diag/else-on-new-line.diag`, `tests/cases/diag/return-on-new-line.diag`, `tests/cases/parse/clauses-line-start.byn`, `tests/cases/parse/except-wasl.byn` |
| V. Roles, not positions | argument particles | `tests/cases/parse/particles.byn`, `tests/cases/diag/argument-needs-particle.diag`, `tests/cases/diag/arguments-swapped.diag`, `tests/cases/diag/unknown-particle.diag`, `tests/cases/diag/repeated-particle.diag`, `tests/cases/diag/particle-as-member-name.diag` |
| VI. Head first | modifier order, `defer` family | `tests/cases/parse/defer-family.byn`, `tests/cases/diag/input-keyword-order.diag`, `tests/cases/diag/input-errdefer.diag`, `tests/cases/diag/defer-failing-without-fails.diag`, `tests/cases/diag/try-in-defer.diag`, `tests/cases/run/errors-defer-failing.byn` |
| VII. One spelling, free composition | input forms and fix-its, style fixes | `tests/cases/diag/input-for.diag`, `tests/cases/diag/input-parenthesized-condition.diag`, `tests/cases/diag/input-csharp-type-name.diag`, `tests/cases/parse/input-forms-one-line.byn`, `tests/cases/run/style-fix-conditions-patterns.byn` |
| VIII. Nothing hidden | `uses`, `fails`, `provide`, owned `Text` | `tests/cases/diag/effect-not-declared.diag`, `tests/cases/diag/unknown-effect.diag`, `tests/cases/diag/effect-bound-exceeded.diag`, `tests/cases/diag/undeclared-error.diag`, `tests/cases/diag/clause-order.diag`, `tests/cases/run/provide-alloc.byn`, `tests/cases/diag/text-needs-copy.diag` |
| IX. Valid by construction | `requires`, `expects`, `Untrusted<T>`, units | `tests/cases/run/struct-requires.byn`, `tests/cases/diag/literal-needs-try.diag`, `tests/cases/diag/checked-field-assignment.diag`, `tests/cases/diag/requires-mixes-fields.diag`, `tests/cases/diag/run-untrusted.diag`, `tests/cases/diag/expects-reads-untrusted.diag`, `tests/cases/run/untrusted-trust.byn`, `tests/cases/run/unit-arithmetic.byn` |
| X. The hoopoe's voice | diagnostic text, JSON, fix-its | `tests/cases/diag-json/fix-and-help.byn`, `tests/cases/diag-json/wrong-particle-fixit.jsonl`, `tests/cases/diag/string-concatenation.diag`, `tests/cases/diag/input-errdefer.diag` |

## Working principles (Epilogue)

| Principle | Tests |
|---|---|
| 1. Performance is a feature | `tests/cases/diag/path-needs-alloc.diag`, `tests/cases/diag/text-needs-copy.diag`, `tests/cases/run/provide-alloc.byn` (explicit allocation/copy costs; throughput tracked by `bench/baseline.sh`) |
| 2. Every keystroke carries meaning | `tests/cases/typed/constrained-by-argument.byn` |
| 3. Brief but complete | `tests/cases/parse/input-forms-one-line.byn` |
| 4. Predictable | `tests/cases/diag/naming-grammar-participles.diag` |
| 5. Elegant by default | `tests/cases/diag/input-parenthesized-condition.diag` |
| 6. Kind to the programmer | `tests/cases/diag-json/fix-and-help.jsonl` |
| 7. Instant feedback | `tests/cases/cli/SelfhostDriverT1Tests/AScriptRunsAndAGlobalOptionBeforeItIsTaken` (single-file script run; REPL is planned and incremental cache is checked by driver cache tests) |
| 8. Joy is a requirement | N/A — qualitative design north star realized through Axioms I–X rather than a single golden case |
| 9. Memory safety is never a build-mode option | `tests/cases/run/memory-index-out-of-range.byn`, `tests/cases/run/overflow-add.byn` |
| 10. Promise as little as possible | N/A — specification governance principle (minimal public contracts and conservative defaults; enforced by spec review and `scripts/ci/contract-diff-check.sh`) |
| 11. Bayān follows its own principles | `tests/cases/diag/input-for.diag`, `tests/cases/diag/input-csharp-type-name.diag`, `tests/cases/diag/semicolon-input.diag` (foreign habits rejected with fix-its; stdlib self-conformance checked by `scripts/ci/std-naming-lints.test.sh`) |
| 12. Head-first word order | `tests/cases/diag/input-keyword-order.diag` |
