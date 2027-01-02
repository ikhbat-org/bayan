# Per-minor audit checklist

Status: active
Release: unscheduled
Sources: `scripts/release/audit-gate.sh`, `docs/audits/2027-01-01-full-codebase/summary.md`

Run once per minor (X.Y). Write the results to `docs/audits/<YYYY-MM-DD>-<slug>/summary.md` (preferred, matching `docs/bayan-roadmap.md`, with `Release: X.Y.Z` in the header and fix/guard commits recorded) or to the single-file form `docs/audits/<YYYY-MM-DD>-X.Y-audit.md`, with each finding in the format below.

## Finding format

`scripts/release/audit-gate.sh <version>` checks two things:

1. An audit report exists for the current minor `X.Y`: a non-empty `docs/audits/<YYYY-MM-DD>-<slug>/summary.md` or top-level `docs/audits/<YYYY-MM-DD>-*.md` whose `Release:` header matches `X.Y` (e.g. `Release: 0.6.0` for `0.6.2`), or whose path names `X.Y` when no `Release:` header is present.
2. Every `*.md` under `docs/audits/`, whatever its name or minor, has no open HIGH finding. A marker counts only at the start of a line (indentation allowed), in one of two forms:

- Checkbox: `- [ ] **HIGH:** <finding>` is open, `- [x] **HIGH:** <finding>` is closed.
- Table row: a cell that is `HIGH` and a cell that starts with `OPEN`, for example `| ID | HIGH | OPEN |`. Close it by writing `FIXED` in the status cell.

MEDIUM and LOW use the same forms and do not block. A HIGH that is accepted rather than fixed is closed only with a link to the decision.

## Compiler audit

Record the base and head commit of the range audited.

- [ ] Frontend (`src/lexer/`, `src/parser/`): recursion depth guards, error recovery, diagnostics.
- [ ] Semantics (`src/semantics/`, excluding `region*.byn`): types, effects, generics, cycles through every type kind.
- [ ] Region and ownership (`region.byn`, `region2.byn`, `ownership.byn`, `ctx.byn`): escapes, aliasing, closure captures.
- [ ] Emitter (`src/emitter/`): drops, helper name collisions, C undefined behaviour; `scripts/hardening/differential.sh` and `determinism.sh`.
- [ ] Runtime (`runtime/`): cancellation, panic unwinding, lifetimes across threads, per-platform branches.
- [ ] Every fixed finding has a regression test.

## Consistency and drift

- [ ] Language shape: a construct behaves the same across every position and type kind it applies to (`docs/audits/2026-12-27-shape-matrix.md`).
- [ ] Grammar: `docs/bayan-grammar.md` matches what the parser accepts and rejects.
- [ ] Manifesto: claims in `docs/manifesto/bayan-manifesto.md` and `docs/bayan-guarantees.md` hold for the shipped compiler.
- [ ] `bash scripts/docs/check.sh` passes.

## Gates

- [ ] Coverage ratchet: `BAYAN_EXE=<driver> bash scripts/quality/coverage.sh` passes; no baseline figure was lowered without a stated reason.
- [ ] Memory safety: `BAYAN_EXE=<driver> bash scripts/hardening/sanitize.sh --lsan` and `--leak-shapes` on Linux; no ratchet row added or raised without a stated reason.
- [ ] Memory and disk bounds: `bash scripts/release/memory-gate.sh`.
- [ ] Fuzz: `BAYAN_EXE=<driver> bash scripts/hardening/fuzz-gate.sh`.
- [ ] `bash scripts/release/audit-gate.sh <version>` passes.

## After the release

- [ ] Parity benchmark: `bash bench/run.sh` and `bash bench/baseline.sh`; compare with the previous minor (`bench/baseline.sh --diff <old.tsv> <new.tsv>`) and record regressions as findings.
