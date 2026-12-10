# Local path dependencies (draft for the owner)

Snapshot: 2026-12-10; a draft for approval, not a decision. Writes no compiler code.
Asked by: Lawh on `~/Developer/ikhbat.org/coordination.md` (Taken, 2026-12-10 lawh → bayan): "local/path package deps (a
package importing `local/lawh` from a sibling directory) — so a demo or Midad can import `kit.ui` without a `kit` symlink
beside the entry file".

## Problem

Lawh (`local/lawh`, a `.lib`) keeps its UI modules in `lawh/src/kit/ui/`, beside its entry module `lawh/src/lawh/`. Midad
(`local/midad`, an `.app`) lives in a sibling directory and wants `import kit.ui`. Today the only way is a directory
symlink named `kit` beside the entry file (Lawh's own demos do this: `lawh/demo/bidi-caret/kit -> ../../src/kit`). A
symlink is invisible in the manifest, does not survive every checkout (Windows), and gives the build key, `bayan audit` and
the language server no package to name. Both manifests already carry `deps: []`.

## Current behaviour

- Modules: a directory is a module, `import a.b` names a module, no circular imports (spec §19.1, `docs/bayan-spec.md:2588`).
- Manifest: `package.byn` is data only, checked against `Package`; the example shows `deps: []` (`docs/bayan-spec.md:2620-2630`).
  The spec gives `deps` no element type and no meaning.
- Dependencies: §19.3 says only "Minimal version selection (Go). Lockfile with content hashes." (`docs/bayan-spec.md:2666`);
  no lockfile name or format exists. The registry and Isnād design is deferred (Appendix B, `docs/bayan-spec.md:3050`).
- The manifest reader accepts `deps` as a field name (`src/semantics/manifest.byn:523`) but stores nothing: `Manifest` has
  no deps field (`src/semantics/manifest.byn:55-77`).
- Project compile: when the path holds a `package.byn`, the driver reads it and calls `fromProject`
  (`src/semantics/cli.byn:174-208`); the entry module is `src/<entry>/` and imports resolve under `src/`
  (`src/semantics/compile.byn:154-183`). A `.lib`'s entry module is the short name (`src/semantics/manifest.byn:789`).
- Path compile (scripts, demos): the package root is the file's own directory (`src/semantics/compile.byn:132-149`,
  `src/driver/build.byn:316-328`). Nothing walks up to a `package.byn` for imports; only the `imports.qualified` lint does
  (`src/semantics/cli.byn:227-240`), and the script build key adds the `package.byn` beside the script for its grammar
  (`src/driver/build.byn:530-534`).
- Import resolution: `resolveImport` joins `c.packageRoot` with the import's segments (`src/semantics/compile.byn:680-703`);
  a first segment `std` goes to the shipped std (`:693-694`, `:744-778`), anything else to a directory under the one
  package root (`:779-805`). A missing directory is BYN2004 `no module` (`:784-793`, `src/semantics/codes.byn:340`), a
  cycle BYN2010 (`compile.byn:719-743`, `codes.byn:346`). Modules are keyed by directory (`compile.byn:476`), so the
  symlink works because `<entryDir>/kit/ui` is a plain directory path. There is one `packageRoot` per compilation
  (`src/semantics/ctx.byn:605`), one capability set and one package name (`src/semantics/cli.byn:201-207`).
- Build key: a project's key hashes `<root>/src` and the `package.byn` bytes (`src/driver/build.byn:457-490`); a script's
  key has a `dir` row per module directory it loaded (`src/driver/build.byn:493-529`).
- Language server: indexes only the folders `initialize` names (`editors/language-server/src/server/server.byn:806-827`)
  and maps a file to its module by the path after the last `/src/` (`editors/language-server/src/workspace/workspace.byn:1167-1184`).
  It has no manifest reader (no `package.byn` or `manifest` in `editors/language-server/src`).
- Tiers: `kit` is the toolchain-bundled tier (`docs/bayan-library-tiers.md:31`); the compiler treats no `kit` root
  specially (no `"kit"` in `src/`).
- `docs/bayan-questions.md` has no open question on deps or lockfiles; Q430 (`:300`) is about finding a package root.

## Options

All three put the declaration in the existing `deps` field of `package.byn` (no new file) as a `Dep { … }` literal,
resolve `path` against the directory holding the declaring `package.byn`, and make cycles and duplicates diagnostics.
They differ in what name an import uses.

**A. Root alias (a manifest symlink).** `Dep { as: "kit", path: "../lawh/src/kit" }` maps the first import segment `kit`
to that directory.
- For: smallest change; `import kit.ui` unchanged; no second manifest read.
- Against: points inside another package, so there is no package identity: no name to lock, no capabilities, no edition.
  A remote dep is a package, not a directory, so the lockfile line and the later registry form would differ in kind.

**B. Package prefix.** `Dep { name: "local/lawh", path: "../lawh" }` and consumers write `import lawh.kit.ui`.
- For: no name a dependency can add ever collides with the consumer's own modules; Go's model.
- Against: one module gets two spellings, `kit.ui` inside Lawh and `lawh.kit.ui` outside, so diagnostics, `bayan fix`
  rewrites and docs differ by caller. Every Midad and demo import changes.

**C. Package with declared roots (recommended).** `Dep { name: "local/lawh", path: "../lawh", roots: ["kit"] }`. The
dependency is a package (its `package.byn` is read and its `name` checked); `roots` lists the top-level module directories
of its `src/` that the consumer may import, under the same names the dependency uses itself.
- For: one spelling per module everywhere; the bound names are written in the consumer's manifest, so a dependency adding
  a directory never changes or breaks the consumer (§19.1: an update never changes what a name means); the identity is a
  package name, which is what a lockfile and a later registry dep carry.
- Against: a root name is global within the consumer, so two dependencies cannot both offer `kit` (a diagnostic, below).

Ruled out: any form that guesses roots by listing the dependency's `src/` (an update would change what a name means, §19.1),
and resolving `path` against the working directory (Bayan has no current directory, Q571, `src/semantics/compile.byn:131`).
None of A to C touches Appendix A.

## Recommendation

Option C. `deps` holds `Dep { name, path, roots }`; a declared root resolves to `<path>/src/<root>/`; the dependency's own
files resolve their imports under its own `src/` and its own `deps`, never the consumer's. Scripts and demos find the
nearest `package.byn` at or above the file, so a Lawh demo reaches `kit.ui` from Lawh's own `src/` and a Midad demo
reaches it through Midad's `deps`. No lockfile is written yet; the line it would hold is fixed now (below).

Tooling:
- `bayan build`, `run`, `check`, `test` on a project: `t26Compile` already reads the manifest (`cli.byn:174-208`); it
  passes the dependency table to `fromProject`. The project build key adds each dependency's `package.byn` bytes and `src`
  tree hash beside the consumer's (`build.byn:457-490`). `bayan test` compiles the consumer's tests only; a dependency's
  `tests/` are never read.
- Path compiles: the driver walks up from the file to the nearest `package.byn` (the walk `importsQualifiedNear` already
  does, `cli.byn:229-240`) and uses its `src/` and `deps` as fallbacks after the file's own directory. The script key's
  `dir` rows already cover every loaded module directory (`build.byn:512-529`); it adds a row for that `package.byn`.
- Language server: on indexing a folder that holds a `package.byn`, read its `deps` and index each dependency's `src/`
  as an extra read-only root; `modulePath` already names a module by the path after `/src/`, which is the dependency's own
  spelling. This needs a manifest reader in the server (it has none).

## Spec text to add

Replace the `deps: [],` example line in §19.2 with
`deps: [Dep { name: "local/lawh", path: "../lawh", roots: ["kit"] }],` and add after §19.2's prose paragraph:

> **Path dependencies.** `deps` lists the packages this one imports from, each a `Dep { name: …, path: …, roots: [ … ] }`
> (partial in 0.5: only `path` sources). `path` is a relative path with `/` separators, resolved against the directory
> that holds this `package.byn`, never the working directory; it names a directory with a `package.byn` whose `name` is
> `name`. `roots` lists top-level module directories of that package's `src/`; each becomes an import root here, so
> `import kit.ui` reads `../lawh/src/kit/ui/`. A dependency's files resolve their own imports under its own `src/` and its
> own `deps`, are checked against its own `capabilities` and `edition` (§19.4), and see nothing of the importing package.
> Its `tests/` are never compiled.
>
> The first segment of an import resolves in this order: `std`; a root declared in `deps`; a module directory of the
> package itself. A root that is also a directory of the package's own `src/` (or, for a file compiled outside a project,
> a directory beside it) is an error, so no name has two meanings. A file compiled outside a project uses the nearest
> `package.byn` at or above it: its own directory first, as before, then that package's `deps` roots, then its `src/`.
>
> Errors: an absolute `path`, or one with no `package.byn`; a `name` that is not the one found there; a root that is
> `std`, is listed twice, or is not a directory of the dependency's `src/`; two dependencies offering one root; one
> package `name` reached through two directories; and a cycle of packages (`local/a` → `local/b` → `local/a`), reported
> with the chain. Import cycles across packages stay BYN2010.
>
> A lockfile line records a dependency as `<name> <source>` with the source `path:<path as written>`; a registry source
> will add a version and a content hash (§19.3). Path dependencies carry no hash: their trees are in the build key.

In §19.3, after the first bullet: "Path dependencies (§19.2) take no part in version selection; a package `name` given by
both a path and a version source is an error until registry sources are specified."

## New diagnostics

All codes `BYN2xxx (next free)`; each needs a `docs/diagnostics-allocated.txt` line and a `docs/diagnostics/` page.

| Name | Message | Help |
|---|---|---|
| depPathAbsolute | dependency `{0}` has the absolute path `{1}` | write the path relative to this `package.byn` |
| depNotFound | no `package.byn` at `{1}` for dependency `{0}` | point `path` at the package's root directory |
| depNameMismatch | `{1}` is the package `{2}`, not `{0}` | write `name: "{2}"`, or fix `path` |
| depRootMissing | `local/lawh` has no module directory `src/{1}/` for root `{1}` | list one of: {2} |
| depRootReserved | `std` cannot be a dependency root | remove it; `std` always means the shipped library |
| depRootDuplicate | root `{0}` is offered by both `{1}` and `{2}` | keep it in one `Dep` |
| depRootShadowsModule | root `{0}` of `{1}` is also the directory `{2}` | rename the directory or drop the root; remove a `kit` symlink once `deps` names it |
| depTwoPaths | `{0}` is reached at both `{1}` and `{2}` | make every package point at one directory |
| depCycle | package cycle: {0} | move the shared modules into a package both depend on |

BYN2004's help (`compile.byn:791`) gains: "or declare the package that has it in `deps`".

## Test cases to add

- `tests/cases/manifest/`: `deps-path-ok`, `deps-path-absolute`, `deps-root-std`, `deps-root-duplicate-in-dep`,
  `deps-field-unknown` (a misspelled `Dep` field, BYN3101).
- `tests/cases/diag/`: `dep-not-found`, `dep-name-mismatch`, `dep-root-missing`, `dep-root-duplicate`,
  `dep-root-shadows-module`, `dep-root-shadows-script-dir` (a `kit/` beside a script plus a `kit` root), `dep-two-paths`,
  `dep-cycle`, `dep-import-cycle-across` (module cycle through a dependency, BYN2010), `dep-capability-bound` (a
  dependency function exceeding the dependency's own `capabilities`), `dep-not-transitive` (a consumer importing a root
  only its dependency declared: BYN2004).
- `tests/cases/run/`: `dep-path-import` (project imports `kit.ui` from a sibling package), `dep-own-imports` (the
  dependency's internal `import kit.text` resolves in the dependency), `dep-transitive` (A → B → C), `dep-script-nearest`
  (a script under `demo/` imports from its package's `src/`), `dep-bare-types` (§19.1 bare imported types through a root).
- `tests/cases/cli/`: `DepBuildKeyTests` (editing a dependency file misses the key), `DepTestSkipsDependencyTests`, and a
  language-server session `dep-goto-definition` under `editors/language-server/sessions/`.

## Open questions for the owner

1. `kit` is the toolchain-bundled tier (`docs/bayan-library-tiers.md:31`). Lawh binding the root `kit` works today because
   nothing ships under `kit`; once the toolchain ships `kit`, should a dependency root `kit` be an error, or may a declared
   dependency override the bundled tier (an "unreleased kit" escape hatch)? This draft allows it and reserves only `std`.
2. Field names: `name`/`path`/`roots`, or `package`/`path`/`modules`? `roots` avoids implying single modules.
3. Is a package's own `src/` a fallback for scripts below it (the Lawh demo case)? It widens script resolution beyond
   the file's directory; without it Lawh's demos keep their symlinks.
4. Capabilities: does the consumer's `capabilities` also bound what its dependencies use (§14), or only each package its
   own? This draft says each its own, which needs per-package capability sets (`cli.byn:201-207` has one).
5. Lockfile: file name (`bayan.lock`?) and whether path dependencies appear in it at all (Cargo lists them without a
   hash). This draft writes no lockfile now.
6. Must a dependency be `kind: .lib`? This draft does not require it.

## Consumer input (2026-12-10)

Midad (board, midad → bayan): option C fits its imports. Two gaps to close before approval:

1. A path dependency has no pin, so Midad would build Lawh's live working tree and lose the sha/tag pin that the phase goal needs. Ask: an optional `rev` on `Dep`, or a checked lockfile line.
2. `../lawh` resolved from `package.byn` breaks for checkouts under `.worktrees/` and for cloud clones. Ask: an override (environment variable or CLI flag), or resolving from the git common directory.

Neon (review): prefers option B (package-prefixed imports) over C; consumer `capabilities` should bound dependencies; require `kind: .lib`; name the lockfile `bayan.lock` now and list path deps in it. Gaps: two paths to one directory (symlinks), whether a script inherits its package's capabilities, no private-module barrier, relative paths of nested path deps in the lockfile.

## Owner decisions (2026-12-10)

- Import form: **B**, package-prefixed (`import lawh.kit.ui`). A package's own `src/` keeps its short root names; a dependency's modules are reached under the dependency's package name. Option C's `roots` list and the `kit`-override question fall away.
- Pinning: optional `rev` on `Dep` (tag or sha); the build checks the sibling checkout is at it and fails otherwise.
- Location: an environment or CLI override of a dependency's path; the default stays relative to `package.byn`.
- Capabilities: the consumer's `capabilities` bound what its dependencies may use.
- Not asked, conservative defaults until the spec text is approved: a dependency must be `kind: .lib`; a script below a package sees that package's `src/`; no lockfile in this release (its name and format come with registry deps).
