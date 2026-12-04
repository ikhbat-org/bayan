# Plan 027: bare imported types (`import std.regex` → `Regex.parse(...)`)

Status: approved 2026-12-04 (owner), in progress
Release: next release after 0.4.3
Sources: owner 2026-12-04 (implicit type import, Neon's five safety rules, docs with a lookup-order diagram);
`docs/handoffs/2026-12-04-std-api-shape.md`; Neon round 2 (agy gem-think)

## Context
Today every type from an imported module is written `module.Type` (spec §19.1 imports modules only), so std reads
`regex.Regex.parse`, `json.Json.parse`, `encoding.Base64.encode`. The owner proposed (2026-12-04), Neon (agy gem-think,
round 2) agreed, and the owner approved with Neon's five safety rules: a plain `import <mod>` makes `<mod>`'s own
public **types** usable bare; functions and constants stay qualified; the qualified form is always legal. Record:
`docs/handoffs/2026-12-04-std-api-shape.md`. Owner additions: tooling resolves collisions (compiler fix, `bayan fix`,
formatter does not guess), hover/lint help with provenance, and the rule is documented in the spec, the book, the
reference pages and the generated site, with a lookup-order diagram. Single-name imports (`{ Regex }`) are not added
(no build benefit; second spelling against Appendix A).

## The rule (goes into spec §19.1 verbatim)
A plain `import <mod>` brings every `public` type declared in `<mod>` (not types it imports, not functions or
constants) into the file's bare type scope; `<mod>.T` stays legal; `import <mod> as <alias>` brings in nothing bare.
Bare type lookup order: type parameters → the file's own module → core (builtins) → bare imported types. A bare name
exported by two plain imports is an error only where it is used (it lists each qualified candidate; `bayan fix` applies
none, since the choice is the user's). A bare use counts as a use of its import.

## Changes by area (one branch `feat/bare-imported-types` off dev; source and goldens in separate commits)
1. **Spec + grammar of names** — `docs/bayan-spec.md` §19.1 (rule, lookup order, collision, `as` opt-out); §19.3 one
   line: when dependency updates land, the update command must rewrite a bare use that the update makes ambiguous to the
   module it resolved to before (no update command or lockfile exists in 0.4; this is a requirement for that spec, plus a
   `work/todo.md` line). `docs/bayan-library-tiers.md` *Naming grammar*: note that `T.parse`/codecs read `Regex.parse`
   after a plain import. New Q entry in `docs/bayan-questions.md` only if a gap turns up.
2. **Semantics, type position** — `src/semantics/typeresolve.byn` bare-name path (~l.411–466): after own-module `lookup`
   and the core builtin checks, before `suggestType`/`unknownType`, scan `c.files[r.file].imports` for plain imports whose
   module has a `public` type `text`; one hit → `checkVisible` + `construct` as the qualified path does (~l.497–503);
   two or more → new ambiguity diagnostic. Remove the `Uptime`/`importsStdTime` special case (l.19–26, l.424).
3. **Semantics, expression position** — `src/semantics/express.byn` bare-name chain (~l.1466–1602): same fallback after
   own-module types and core names, before `t17ReportUndefined`; remove the `Uptime` arm (l.1595–1600).
4. **Alias tracking** — `src/semantics/compile.byn` import registration (~l.802–806) stores `alias → module` only; add a
   per-file flag (or set) marking which entries were written with `as`, so `as` opts out. Struct field added where the
   file record is built (`compile.byn:572`, `cli.byn:336`, `builtins.byn:704`, `diag.test.byn:127`).
5. **Diagnostics** — one new error in 2000–3999 (next free code at implementation): "`Regex` is exported by `std.regex`
   and `app.text`" with help listing `regex.Regex` / `text.Regex`; a `diag/` case each for: collision at use site, no
   error when the colliding name is unused, `as` stays qualified-only, own module wins, core wins (`List`), transitive
   type not brought in, non-`public` type not brought in. `docs/diagnostics/` page via the usual generator.
6. **Opt-in lint** — `imports.qualified` (style-lint range next to BYN1072–1080, `.none` by default): a bare imported
   type is reported with a fix to the qualified form; `bayan fix` applies it (typed-fix path in
   `src/driver/fix.byn`). `diag/` case + spec §19.2 `lints` list.
7. **Std cleanup** — drop `type Glob = path.Glob` in `lib/std/fs/glob.byn:5` if it exists only as the workaround.
8. **Call sites** — bare form in `site/examples/start-whats-new.byn`, `site/examples/cookbook-regex.byn`,
   `site/content/cookbook-strings.page:29`; compiler-internal sites (`src/driver/goldenprograms.byn`, `quality.byn`,
   `mutate.byn`, `bounds.byn`, `cinventory.byn`) only where they are user-facing example text, otherwise left alone.
9. **Language server** — `editors/language-server/src/server/server.byn`: completion offers bare imported types; hover on
   a bare type shows its module (`Regex — std.regex`); definition follows the resolved type. No code actions (the server
   has none today; one line in `work/todo.md`).
10. **Docs and site** — `site/content/book-11-modules.page` (replace "You import a whole module, never a single name"
    section with the rule, collision example with real compiler output from the new `diag/` case, `as` opt-out),
    `site/content/ref-declarations.page` or the reference page holding imports, `ref-std.page` examples,
    `whats-new.page`. **Diagram**: inline SVG (precedent `book-13-memory.page:21`, brand palette) of the lookup order as
    four nested rings/steps — type parameters → own module → core → plain imports — with "two imports → error at use"
    and "`as` → qualified only" callouts; same SVG in the book chapter and the reference page. Spec gets an ASCII version.
    Pages show the current release, so site changes ride the next release commit (memory: release updates Pages).
11. **Bootstrap** — regenerate `bootstrap/bayan.c` per the land rule (bootstrap-fresh), separate commit.

## Verification
- `bayan test tests/cases --only 'diag/<new class>/'` and the run/ case for a bare `Regex.parse` program; the existing
  `lib/std/time/uptime.test.byn` must still pass after the special case is removed.
- Break-test: revert the fallback → new run/ case fails; drop the collision check → collision diag case fails.
- `bash site/check-examples.sh` and `site/build.sh` render the book + reference pages; open the SVG in the built page.
- LSP: the server's own tests for completion/hover plus one new case each.
- Full suite on wp1 (`bash scripts/test.sh`), Windows goldens on wlt1, `laws-check.js --run`, `structure-audit.js`,
  `bash scripts/ci/pre-push.sh` steps locally, then `/code-review --fix` on the branch, merge `--no-ff` into dev.
- Progress log entry in `docs/bayan-progress-log.md`; handoff status line updated to "decided 2026-12-04".
