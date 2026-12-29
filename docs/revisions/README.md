# Revisions

Version: 0.5.10-dev (matches `bayan --version`)

After round 3's documentation deliverables, `docs/bayan-spec.md`, `docs/bayan-grammar.md` and `docs/bayan-style.md` change only through a numbered revision here (HANDOFF round 3 §32).

- File: `NNNN-title.md`, four digits, next = highest + 1, kebab-case title.
- Sections: **Problem**, **Decision**, **Sections** (spec sections changed), **Codes** (diagnostics added, changed, retired), **Sūq files** (affected or added; a revision that adds a feature adds its Sūq use), and, when it amends a design document, **Effect on work already done** and the **Diff**.
- A revision is applied to the spec in one commit; the file stays as the record.
- The agent never changes the frozen documents on its own: a conflict it finds becomes a draft revision (`Status: draft`) for the user to accept.
- New features are built from the current design documents; a revision's diff drives the changes to features already built.
- An erratum (a counting or wording error that leaves the decision's meaning unchanged) is fixed in place, with a line in the status: `Erratum (YYYY-MM-DD): …` saying what was corrected. Keep the original text beside the correction only when the meaning changes; then it is a new revision, not an erratum.
- Precedence (revision 0022): an unapplied revision outranks the SPEC text it changes. Addenda, drafts, plans and owner decisions take effect when a revision records them. Between two revisions, the later one wins. Addenda folded before revision 0022 (handoff addenda 001 and 002, design round 3 addendum 1) stay as applied.
- Compatibility (revision 0022): adding or narrowing an `expects` or `requires` on a released public function or type is a breaking change (SPEC §19.4).
- Syntax freeze (revision 0023): until the 0.3.0 release tag exists, no revision adds, removes or renames a keyword, operator, clause or grammar form; 0024 (numeric conversions) is the last one admitted. Errata, status tags, consistency fixes and removals of unbuilt text are allowed.

## Index

| Revision | Title | Status |
|---|---|---|
| [0026](0026-units-duration-uptime.md) | Units, `Duration` and `Uptime` | draft |
| [0027](0027-concurrency.md) | Concurrency: `scope`, `spawn`, cancellation, streamed child processes | draft |
| [0029](0029-generators.md) | Generators (`yield` iterators), v1 | done |
| [0030](0030-float-digits.md) | `digits:` on floats | done |
| [0031](0031-float-case.md) | `case:` on floats | draft |
| [0032](0032-float-notation.md) | A notation option for floats | draft |
| [0033](0033-float-parse-guarantees.md) | Float parse guarantees | draft |
| [0034](0034-concurrency-phase-2.md) | Concurrency phase 2: workers, sending and sharing, locks and shared state | draft |
| [0035](0035-l22-type-first-locals.md) | Type-first local and loop bindings (L22) | applied |
| [0036](0036-empty-pattern-bind-error.md) | `X is { } k` is an error (#123) | applied |
| [0037](0037-module-local-extensions.md) | Module-local extensions (decision 033 P5) | draft |
| [0038](0038-diagnostic-codes.md) | Diagnostic codes that can be read | draft |
