# Brief (ccc): path dependencies — spec text for the owner's 2026-12-10 picks
Status: open
Release: unscheduled
Sources: docs/design/2026-12-10-local-path-dependencies.md

**Branch:** `docs/path-deps-spec`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal
`docs/design/2026-12-10-local-path-dependencies.md` drafted spec text for option C (flat `roots`). The owner chose
differently on 2026-12-10 (section *Owner decisions* at the end of that doc). Write the spec text, diagnostics table and
test list for what the owner chose, so the owner can approve it and the build can start. This is text only: no compiler
changes.

Owner decisions (binding, do not re-open):
- Import form **B**, package-prefixed: a dependency's modules are reached under the dependency's package name
  (`import lawh.kit.ui`); a package's own `src/` keeps its short root names. No `roots` list.
- Optional `rev` on `Dep` (tag or sha): the build checks that the dependency's checkout is at it and fails otherwise.
- An environment variable or CLI flag overrides a dependency's path; the default stays relative to `package.byn`.
- The consumer's `capabilities` bound what its dependencies may use.
- Conservative defaults until approved: a dependency must be `kind: .lib`; a script below a package sees that package's
  `src/`; no lockfile in this release.

## How
1. Read `AGENTS.md`, then the design doc in full, then `docs/bayan-spec.md` §19 (19.1 imports, 19.2 manifest, 19.3, 19.4)
   and §14 (capabilities), `docs/bayan-library-tiers.md`, and the code the design doc cites (`src/driver/cli.byn`,
   `src/semantics/compile.byn` import resolution). Never guess names, flags or line numbers: cite what you read.
2. In the design doc, add a section `## Spec text (owner picks)` after *Owner decisions*. It replaces the option-C
   *Spec text to add*, *New diagnostics* and *Test cases to add* sections; mark those three "superseded by …" in one line
   each, do not delete them. The new section holds:
   - The §19.2 / §19.3 / §14 text, as blockquotes ready to paste, covering: the `Dep` fields (`name`, `path`, `rev`);
     how the import prefix is derived from the package name (e.g. `local/lawh` → `lawh`), and what happens when that
     prefix equals one of the package's own module directories or `std`; resolution order of an import's first segment;
     the override (propose one env var spelling and one CLI flag spelling; check `src/driver/cli.byn` for existing flag
     style and env var naming such as `BAYAN_*`); how `rev` is checked (which git query, and whether a dirty working
     tree at the right sha passes — pick the conservative answer and say so); `kind: .lib`; capability bounding;
     transitive deps; cycles; two paths to one package; what a script below a package sees.
   - A diagnostics table (name, message, help) in the style of the old one; codes `BYN2xxx (next free)`.
   - A test list (`tests/cases/manifest/`, `diag/`, `run/`, `cli/`, language-server session) covering every rule.
   - `### Questions left for the owner`: only what the picks above do not decide, each with both options and your
     recommendation.
3. Do not edit `docs/bayan-spec.md` itself; the text goes in after approval.
4. Run `bash scripts/docs/check.sh` and fix what it reports for your file. Commit (conventional prefix `docs:`, no AI
   attribution), push the branch.

## Report (last message)
What the new section decides, the open questions, the check result.
