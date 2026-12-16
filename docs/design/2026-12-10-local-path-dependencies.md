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

Superseded by *Spec text (owner picks)* below (owner decisions, 2026-12-10).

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

Superseded by *Spec text (owner picks)* below (owner decisions, 2026-12-10).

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

Superseded by *Spec text (owner picks)* below (owner decisions, 2026-12-10).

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

## Spec text (owner picks)

Text for the owner's decisions, to paste into `docs/bayan-spec.md` after approval. Round 1 (above) chose the import
form, `rev`, the path override and the capability bound. Round 2 (2026-12-10) decided Q1 to Q4 of the first draft as
(a) each, and added a git-ignored local override file, an explicit opt-out of the `rev` check, non-fatal rev failures
in `check` and the language server, and the fixes in section 2 of `assets/2026-12-10-path-deps-fable-review.md`. Where
a rule is still open, the text takes the conservative choice, and *Questions left for the owner* lists it.

Facts this text builds on (read 2026-12-10, `dev` at `90ef7e3ad`):
- A `.lib`'s entry module is `camelOf` of the part of `name` after `/` (`t10ShortName`, `t10EntryModule`,
  `src/semantics/manifest.byn:782-789`); a package name is two kebab names around one `/` (`t10IsPackageName`,
  `manifest.byn:811-818`).
- CLI flags take their value as the next argument (`--mode safe`, `--package <root>`: `src/driver/build.byn:70`, `:121`);
  a bad value prints `bayan: …` and stops (`build.byn:74`). Environment variables are `BAYAN_*` (`BAYAN_CC`,
  `src/driver/doctor.byn:172`; `BAYAN_CACHE`, `src/driver/cache.byn:14`). There is no `src/driver/cli.byn`; the
  project/path split is in `src/semantics/cli.byn:165-222`.
- `distReadSource` already asks git for a directory's commit and dirtiness: `rev-parse HEAD`, then
  `status --porcelain -- .` (`src/driver/dist.byn:291-314`).
- A package with no `capabilities` is unbounded: BYN6004 runs only when the list is present
  (`src/semantics/effects.byn:319-353`); the capability effects are `net`, `fs`, `process`, `env`
  (`effects.byn:80`).
- A project build key accepts only loaded files under `src/` (`t5ProjectHolds`, `src/driver/build.byn:481-490`).
- `t26Compile` has no `process` or `env` effect (`src/semantics/cli.byn:172`), so the git calls of the `rev` check and
  the reading of `BAYAN_DEPS` live in the driver, which passes their results in.
- The repository holds 19 `package.byn` files under `tests/cases/` (all `diag/` directory cases), plus
  `src/package.byn`, `editors/language-server/package.byn` and fixtures under `tests/parity/`.

### §19.1, one sentence added after the first paragraph

> A dependency's modules are imported under its package prefix (§19.2): `import lawh.kit.ui` reads `src/kit/ui/` of
> the package `local/lawh`.

### §19.2, example and new paragraphs

Replace `deps: [],` in the example with `deps: [Dep { name: "local/lawh", path: "../lawh", rev: "v0.4.0" }],` and add
after the prose paragraph:

> **Path dependencies** (partial in 0.5: only `path` sources). `deps` lists the packages this one imports from, each a
> `Dep { name: …, path: …, rev: … }`, at most one `Dep` per `name`.
>
> - `name` is the dependency's package name (`local/lawh`). The directory `path` names must hold a `package.byn`
>   whose `name` is the same and whose `kind` is `.lib`; an `.app` cannot be a dependency.
> - `path` is relative, with `/` separators, and resolved against the directory that holds this `package.byn`, never a
>   working directory (Bayan has none).
> - `rev` (optional) is a tag or a full commit sha (40 or 64 hex digits). The build checks that the dependency's
>   checkout is at it (below). Without `rev`, the build uses the directory as it is.
> - The field name `as` is reserved for a later prefix alias; a `Dep` with `as` is an error.
>
> **Import prefix.** A dependency's modules are imported under its *prefix*: the part of its `name` after `/`, in
> camelCase, which is also the dependency's own entry module name (`local/lawh` → `lawh`, `acme/date-time` → `dateTime`).
> `import lawh.kit.ui` reads `src/kit/ui/` of the dependency; the segments after the prefix are the dependency's own
> spelling, so inside Lawh the same module is `import kit.ui`. An import of the prefix alone (`import lawh`) names no
> module and is an error; the dependency's entry module is `lawh.lawh`. A package's own `src/` keeps its short root
> names. Every module under a dependency's `src/` can be imported; `public` is the only barrier.
>
> A prefix must not be `std`, `core` or `kit` (the library tiers), must differ from every other dependency's prefix in
> the same `deps`, and must not be a top-level directory of the package's own `src/` (for a script, also of the
> directory beside it). Each of these is an error at the `Dep`, so no first segment has two meanings and an update
> never changes what an import means (§19.1). Two packages with one short name (`acme/ui`, `local/ui`) cannot both be
> dependencies.
>
> **Resolution.** The first segment of an import resolves in this order: `std`; a dependency prefix of the importing
> file's package; a module directory of that package. A dependency's files resolve their imports under its own `src/`
> and its own `deps`, never the importer's; they are checked against their own `edition` (§19.4) and their own
> `capabilities`, bounded by the importer's (§14). A dependency whose `edition` this toolchain does not support is an
> error at the `Dep`, as it is for the package itself. Its `tests/`, `*.test.byn` files and `test` blocks are never
> compiled.
>
> **Transitive dependencies.** Dependencies are not re-exported: a package imports only the prefixes in its own `deps`.
> When two packages in one build depend on one `name`, both must reach the same directory (compared after symlinks
> are resolved), and it is compiled once; two directories for one `name` is an error naming both. Their `rev`s must
> resolve to the same commit; two that do not are an error naming both manifests, reported before either checkout is
> compared with its `rev`. A cycle of packages (`local/a` → `local/b` → `local/a`, or a package that lists itself) is an
> error naming the chain. An import cycle that runs through a dependency stays BYN2010.
>
> **Overriding a path.** Three sources can replace the `path` of every `Dep` with a given `name` in the build,
> transitive ones included. From strongest to weakest:
>
> 1. `--dep <name>=<path>`, repeatable, on `build`, `run`, `check`, `test` and `dist`. The path must be absolute. A
>    `--dep` naming a package the build does not reach is an error.
> 2. The environment variable `BAYAN_DEPS`: entries `<name>=<path>` separated by `;`. Each entry is split at its first
>    `=`; the path must be absolute and must not contain `;`. An entry that matches nothing is ignored, so one variable
>    can serve several projects.
> 3. The local file `package.local.byn` beside the `package.byn` of the package being built (only that one, never a
>    dependency's). It is data checked against `LocalPackage`, with one field, a map from package name to path:
>    `LocalPackage { deps: ["local/lawh": "../../lawh"] }`. A path is absolute, or relative with `/` separators to the
>    directory holding `package.local.byn`. An entry that matches nothing is ignored. The file must be ignored by git:
>    inside a git work tree, a `package.local.byn` that git does not ignore is an error, so it is never committed.
>
> Then `package.byn`. `build`, `run`, `check`, `test` and the language server read all three (the language server reads
> `BAYAN_DEPS` from its own environment, which an editor started from a desktop launcher may not pass on; the local
> file covers that case). An override changes only where the package is read: its `name`, `kind` and the `rev` of every
> `Dep` that names it are checked as before. `dist` takes `--dep` and `BAYAN_DEPS`, and refuses to build when
> `package.local.byn` overrides any dependency of the build.
>
> **Checking `rev`.** For each `Dep` with a `rev`, the driver runs git in the dependency's directory:
> `git rev-parse --verify --quiet <rev>^{commit}` for a full sha, `git rev-parse --verify --quiet refs/tags/<rev>^{commit}`
> otherwise (so a branch name never matches), then `git rev-parse HEAD`, then
> `git status --porcelain --ignored -- package.byn src`. The check passes only when both commits are equal and the
> status prints nothing: a change to `package.byn` or under `src/`, an untracked file there, or a file git ignores
> under `src/` fails it, because each would be compiled or read without being part of `rev`. Changes elsewhere in the
> dependency's checkout (demos, `tests/`, scratch files) do not. Without git on `PATH`, or outside a git work tree, a
> `Dep` with `rev` fails. The check runs on every build, before the build cache is consulted.
>
> The commit a `rev` resolves to is part of the build key, and `build`, `test` and `dist` print it, one line per pinned
> dependency on stderr (`run` prints it only when the build cache misses, so a cached program's output is unchanged).
> A tag can be moved or re-created locally, so only a full sha is an exact pin; the printed and keyed commit shows what
> a tag resolved to.
>
> A failed `rev` check stops `build`, `run`, `test` and `dist`. For `check` and the language server it is an error at
> the `Dep`, and the compile continues with the dependency's directory as it is, so the rest of the package's
> diagnostics still appear.
>
> **Working on both packages.** `--dep-unpinned <name>` (repeatable, on `build`, `run`, `check` and `test`) and the
> environment variable `BAYAN_DEPS_UNPINNED` (names separated by `;`) skip the `rev` check for those dependencies,
> after their path is overridden or not. Each build prints one warning per skipped dependency on stderr. A name that
> matches no `Dep` with a `rev` is an error for the flag and ignored for the variable. `dist` refuses to build while
> either names a dependency of the build. The `rev` in `package.byn` stays as written, so a live edit never needs the
> pin removed.
>
> **Scripts.** A file compiled outside a project (`bayan run demo/x.byn`) uses the nearest `package.byn` at or above its
> directory, if any. The walk stops after the first directory that holds a `.git` entry (the repository root, a
> worktree's root included) or at the filesystem root. Its imports resolve `std`, then that package's dependency
> prefixes, then the script's own directory, then that package's `src/`. A top-level directory beside the script with
> the name of a `src/` module is an error unless both are the same directory (a symlink to it). Errors in that
> `package.byn` are reported and stop the compile, as for a project. The script is not bounded by that package's
> `capabilities`, as before; the package's own functions are still checked against its list.
>
> **Lockfile.** None in this release; `rev` is the pin. The lockfile's name and format come with registry dependencies
> (§19.3).

### §19.3, first bullet extended

> - Minimal version selection (Go). Lockfile with content hashes. Path dependencies (§19.2) take no part in version
>   selection and write no lockfile; `rev` pins them.

### §21.4, *Outputs* and *Projects*

After "It refuses a dirty git tree without `--allow-dirty`." in *Outputs*:

> With path dependencies, `dist` requires a `rev` on every `Dep` of the build, transitive ones included, and
> `BUILDINFO.json` records each dependency's `name`, `rev` and resolved commit beside the source commit. It refuses an unpinned
> dependency, an override from `package.local.byn`, and a `rev` check skipped by `--dep-unpinned` or
> `BAYAN_DEPS_UNPINNED`. `--allow-dirty` does not relax these.

In *Projects*, the `.gitignore` that `bayan new` writes gains `/package.local.byn`.

### §14, after *Package capabilities are an upper bound*

> A dependency's `capabilities` must be a subset of those of every package that lists it in `deps` (§19.2), so the
> package being built bounds its whole dependency graph. A dependency with no `capabilities` list is unbounded, and only
> a package with no list may depend on it. An empty list is a list: a package with `capabilities: []` is bounded to
> no capability effects. The dependency's own functions are then checked against its own list (BYN6004), which is
> within the importer's.

### Diagnostics

Shape errors in a `Dep` reuse the manifest codes: an unknown field (`roots`) BYN3101; a `name` that is not a package
name, an absolute `path` or one with `\`, a `rev` that is neither a tag name nor a full sha, a `name` listed twice, or
`deps` not a list of `Dep` BYN3102; a missing `name` or `path` BYN3103. The reserved field `as` is BYN3101 with the
help "`as` is reserved for a prefix alias". The same codes check `package.local.byn` against `LocalPackage`.

The cross-package rules get new codes, all `BYN2xxx (next free)`, each with a `docs/diagnostics-allocated.txt` line
and a `docs/diagnostics/` page. They are reported at the `Dep` in the `package.byn` that declares it, except
`depPrefixShadowsScriptDir` (at the import), `depLocalNotIgnored` and `depLocalOverrideUnknownPath` (in
`package.local.byn`). Under `check` and the language server the five `depRev*` codes do not stop the compile.

| Name | Message | Help |
|---|---|---|
| depNotFound | no `package.byn` at `{1}` for dependency `{0}` | point `path` at the package's root directory, or override it in `package.local.byn` or with `--dep {0}=<path>` |
| depNameMismatch | `{1}` holds the package `{2}`, not `{0}` | write `name: "{2}"`, or fix `path` |
| depNotLibrary | `{0}` is an app; a dependency must be a library | depend on a package with `kind: .lib` |
| depEditionUnsupported | `{0}` uses edition {1}, which this toolchain does not support | use a toolchain that supports edition {1}, or pin `{0}` to an older `rev` |
| depPrefixReserved | dependency `{0}` would be imported as `{1}`, which names a library tier | depend on a package with another name; `std`, `core` and `kit` are reserved |
| depPrefixDuplicate | `{1}` and `{2}` would both be imported as `{0}` | keep one of them; two packages with one short name cannot both be dependencies |
| depPrefixShadowsModule | dependency `{0}` is imported as `{1}`, which is also the directory `{2}` | rename the directory; a symlink to the dependency can go once `deps` names it |
| depPrefixShadowsScriptDir | `{0}` beside this script is a different directory from `src/{0}/` of `{1}` | remove or rename one; a symlink to `src/{0}/` is allowed |
| depTwoPaths | `{0}` is reached at both `{1}` and `{2}` | make every `Dep` for `{0}` point at one directory, or override it in `package.local.byn` |
| depCycle | package cycle: {0} | move the shared modules into a package both depend on |
| depCapabilityWider | `{0}` declares `.{1}`, which `{2}` does not | add `.{1}` to `capabilities` here, or drop the dependency |
| depUnbounded | `{0}` declares no `capabilities`, so `{1}` cannot bound it | add a `capabilities` list to `{0}` |
| depRevConflict | `{0}` is pinned to `{1}` in `{2}` and to `{3}` in `{4}`, which are different commits | pin both to one `rev` |
| depRevNotFound | `{0}` has no tag or commit `{1}` at `{2}` | fetch it there, or fix `rev`; a sha must be written in full |
| depRevMismatch | `{0}` at `{2}` is at `{3}`, not `{1}` | check out `{1}` there, or pass `--dep-unpinned {0}` while you work on both |
| depRevDirty | `{0}` at `{2}` has changed, untracked or ignored files in `package.byn` or `src/`, so it is not exactly `{1}` | commit or remove them, or pass `--dep-unpinned {0}` while you work on both |
| depRevNoGit | `{0}` pins `rev: "{1}"`, but `{2}` is not in a git work tree, or git is not on `PATH` | build from a git checkout, or pass `--dep-unpinned {0}` |
| depLocalNotIgnored | `package.local.byn` is not ignored by git | add `package.local.byn` to `.gitignore`; it holds paths of this checkout only |
| depLocalOverrideUnknownPath | `package.local.byn` points `{0}` at `{1}`, which does not exist | fix the path, or remove the entry |

An import of a bare prefix (`import lawh`) is BYN2004 with the help "import a module under it, such as `lawh.lawh`";
BYN2004's help (`src/semantics/compile.byn:791`) also gains "or declare the package that has it in `deps`".

Override and opt-out mistakes are CLI errors (`bayan: …`, as for `--mode`), not diagnostics:
- `bayan: --dep expects <name>=<path>, got \`{0}\``
- `bayan: the --dep path for \`{0}\` must be absolute`
- `bayan: --dep \`{0}\` names no dependency of this build`
- `bayan: BAYAN_DEPS entry \`{0}\` must be <name>=<absolute path without ;>`
- `bayan: --dep-unpinned \`{0}\` names no dependency with a rev`
- `bayan: dist: \`{0}\` has no rev; dist needs every dependency pinned`
- `bayan: dist: \`{0}\` is overridden by package.local.byn; remove the entry or pass --dep`
- `bayan: dist: the rev check of \`{0}\` is skipped (--dep-unpinned or BAYAN_DEPS_UNPINNED)`

Printed lines, stderr, not diagnostics: `bayan: dep {0} at {1} ({2})` (name, commit, `rev` as written) and
`bayan: warning: dep {0} is unpinned; rev {1} is not checked`.

### Tests to add

Expected text is generated with `BAYAN_UPDATE=1` once the build lands, never typed by hand.

- `tests/cases/manifest/`: `deps-ok` (a `Dep` with all three fields), `deps-field-unknown` (`roots`, BYN3101),
  `deps-field-as-reserved` (BYN3101), `deps-name-invalid`, `deps-path-absolute`, `deps-path-backslash`,
  `deps-rev-short-hex` (no diagnostic: a short hex string reads as a tag name), `deps-rev-invalid`, `deps-name-twice`,
  `deps-not-list` (BYN3102), `deps-name-missing`, `deps-path-missing` (BYN3103), `local-ok`, `local-field-unknown`,
  `local-not-map` (BYN3102).
- `tests/cases/diag/` (directory cases holding sibling packages): `dep-not-found`, `dep-name-mismatch`,
  `dep-not-library`, `dep-edition-unsupported`, `dep-prefix-std`, `dep-prefix-core`, `dep-prefix-kit`,
  `dep-prefix-duplicate`, `dep-prefix-shadows-module`, `dep-prefix-shadows-entry` (an app's `src/app/` and a dependency
  named `x/app`), `dep-prefix-shadows-script-dir`, `dep-prefix-script-symlink-ok`, `dep-two-paths`,
  `dep-same-dir-two-spellings-ok` (`../lawh` and `../x/../lawh`), `dep-cycle`, `dep-self`, `dep-import-cycle-across`
  (BYN2010), `dep-prefix-alone` (BYN2004 help), `dep-not-transitive` (a consumer importing its dependency's
  dependency: BYN2004), `dep-sees-no-importer` (a dependency importing a module of the consumer: BYN2004),
  `dep-capability-wider`, `dep-capability-unbounded`, `dep-capability-unbounded-ok` (no list on either side),
  `dep-capability-empty-list` (`capabilities: []` bounds a dependency to none), `dep-capability-own` (a dependency
  function using an effect outside the dependency's own list: BYN6004 naming the dependency), `dep-script-unbounded`
  (a script below a package with `capabilities` uses `.net`: no diagnostic), `dep-manifest-error` (an error in the
  dependency's `package.byn`, reported at that file), `dep-local-unknown-path`.
- `tests/cases/run/`: `dep-path-import` (`import lawh.kit.ui` from a sibling package), `dep-entry-module`
  (`import lawh.lawh`), `dep-kebab-prefix` (`acme/date-time` imported as `dateTime`), `dep-own-imports` (the
  dependency's `import kit.text` resolves in the dependency), `dep-transitive` (A → B → C, each importing only its own
  `deps`), `dep-diamond` (A → B, A → C, B → C, C compiled once), `dep-script-src` (a script under `demo/` imports its
  package's `src/`), `dep-script-deps` (a script imports its package's dependency), `dep-bare-types` (§19.1 bare
  imported types through a prefix), `dep-tests-skipped` (a dependency's failing `test` block does not run),
  `dep-local-override` (`package.local.byn` with a relative path).
- `tests/cases/cli/`:
  - `DepOverrideTests`: flag, variable, local file; flag over variable over local file over `package.byn`; override of
    a transitive `Dep`; relative flag path rejected; relative local path accepted; variable entry split at the first
    `=` (a path with `=`); `;` in a path rejected; malformed entry; unused `--dep`; unused `BAYAN_DEPS` and local
    entries ignored; `name` still checked at the override path; a dependency's own `package.local.byn` not read.
  - `DepLocalFileTests` (makes a git repository in a temp directory): not ignored by git is `depLocalNotIgnored`;
    ignored passes; outside a work tree passes.
  - `DepRevTests` (git repositories in a temp directory): tag match; full sha match; branch name rejected; short sha
    rejected; other commit; dirty `src/` file; dirty `package.byn`; untracked file under `src/`; ignored file under
    `src/` fails; untracked or dirty file outside `package.byn` and `src/` passes; no work tree; `rev` checked on a
    build-cache hit; a moved tag misses the build key and prints the new commit; conflicting pins in two manifests give
    `depRevConflict` naming both; a tag and its sha in two manifests pass; `check` reports a rev failure and still
    reports a type error elsewhere; `build`, `run`, `test` stop on it.
  - `DepUnpinnedTests`: flag and variable skip the check and print one warning each; unknown name for the flag is an
    error, for the variable ignored.
  - `DepDistTests`: an unpinned `Dep` refused; a local-file override refused; `--dep-unpinned` refused;
    `BAYAN_DEPS_UNPINNED` refused; `--allow-dirty` does not relax them; `--dep` accepted with the `rev` checked; the
    dist record holds each dependency's name, `rev` and commit.
  - `DepBuildKeyTests`: editing a dependency file or its `package.byn` misses the key; a script's key gains the
    nearest `package.byn` and each dependency's; the resolved commit is in the key.
  - `DepScriptWalkTests`: the walk stops at the repository root (a `package.byn` above the root is not used) and at a
    worktree root (`.git` as a file).
  - `DepTestSkipsDependencyTests`: `bayan test` never reads the dependency's `tests/`.
  - `tests/parity/cli-scaffold/`: the expected `.gitignore` of `bayan new` and `bayan init` holds `/package.local.byn`.
- Language server, `editors/language-server/sessions/`: `dep-goto-definition` (from `lawh.kit.ui` in the consumer to
  the file in the dependency), `dep-completion-prefix` (completing after `lawh.`), `dep-override-env` (the server reads
  `BAYAN_DEPS` from its environment), `dep-override-local` (the server reads `package.local.byn`), `dep-rev-dirty`
  (a dirty dependency gives one `depRevDirty` at the `Dep` and the consumer's other diagnostics still arrive).

### Build notes (not spec text)

- `t26Compile` (`src/semantics/cli.byn:174-208`) reads each dependency's `package.byn` and passes a table
  name → (prefix, directory, capabilities, edition) to `fromProject`; `resolveImport`
  (`src/semantics/compile.byn:680-805`) then picks the root by the importing file's package instead of the one
  `c.packageRoot` (`src/semantics/ctx.byn:605`), the way it already keeps `std` modules away from package modules
  (`compile.byn:705-716`).
- Capability checks become per package: `effects.byn:321` and `:342` read one `c.capabilities` and one `c.packageName` per
  compilation today.
- `t5ProjectHolds` (`src/driver/build.byn:485`) learns that dependency files are not under `src/`; the project key
  (`build.byn:470`) adds each dependency's `package.byn` bytes, `src` tree hash and resolved commit, sorted by `name`.
- The `rev` check reuses `distReadSource`'s git calls (`src/driver/dist.byn:291-314`), scoped to `package.byn src` with
  `--ignored`, and adds the `^{commit}` query. It runs in the driver; `t26Compile` receives the results (and, for
  `check`, turns failures into diagnostics at the `Dep`).
- The language server needs a manifest reader (it has none) to index each dependency's `src/` as a read-only root, and
  must run the `rev` check through the same driver code.
- Audit before the script walk lands: for each of the 19 `package.byn` files under `tests/cases/` and for
  `src/package.byn`, `editors/language-server/package.byn` and the `tests/parity/` fixtures, list the files compiled
  as scripts below it, and check that resolution and build keys are unchanged or that the expected files are
  regenerated on purpose.

### Questions left for the owner

**Decided 2026-12-10 (owner, Fable advising; Neon unavailable):** each question below takes its recommendation, so
1, 2, 4, 5, 6 and 7 are (a) and 3 is (b), built with path deps: a read-only command prints each dependency, transitive
ones included, as `name path rev`, and works before the dependency directories exist. `dist` keeps accepting `--dep`
and `BAYAN_DEPS` (the `rev` is still checked); only `package.local.byn` is refused, and a `--dep` for the same name does
not lift that refusal. Settled during the build: whether the `rev` check must also cover C sources a dependency adds
from outside `src/`, and whether `as` parses as a field name in `package.byn` (it is reserved either way).
Review: `docs/design/assets/2026-12-10-path-deps-round3-fable.md`.

Q1 to Q4 of the first draft are decided: (a) each (`import lawh` alone is an error; the capability bound is declared;
a script stays unbounded; every module is importable). The rules above follow them.

1. **`dist` and `package.local.byn`.** (a) `dist` refuses to build while the local file overrides a dependency
   (written above). (b) `dist` ignores the local file and reads `package.byn` and the flag. Recommendation: (a). A
   release built from a path only this checkout knows should fail loudly, not silently switch to another directory.
2. **Must `package.local.byn` be ignored by git?** (a) Yes: inside a work tree, a file git does not ignore is an
   error (written above). (b) A warning only. Recommendation: (a). A committed local file breaks every other checkout.
3. **Cloud clones: where the dependency comes from.** `Dep` has no URL, so a setup script must clone Lawh and repeat
   its `rev`. (a) Accept that duplication for now (written above). (b) Add a command that prints each `Dep` as
   `name path rev` lines for setup scripts to read. Recommendation: (b) before a second consumer needs it. It is
   read-only and adds no field to `Dep`.
4. **`dist` with path dependencies.** (a) Require a `rev` on every `Dep` and record each dependency's commit (written
   above). (b) Record the commits only, and allow an unpinned `Dep`. Recommendation: (a). A release that cannot be
   rebuilt from its record defeats `dist`.
5. **Cost of the `rev` check.** Three git processes per pinned dependency on every build, `run` loops included.
   (a) Run them every time (written above). (b) Skip them when the dependency's `.git/HEAD` and index are unchanged
   since the last check. Recommendation: (a) until a `run` loop measures slow. (b) is a cache whose misses are
   correctness bugs.
6. **Prefix alias.** Without `as`, two packages with one short name cannot both be dependencies. (a) Accept that, and
   reserve `as` (written above). (b) Add `as: "ui2"` now. Recommendation: (a). Reserving the name keeps (b) open
   without a breaking change.
7. **A dependency with a newer `edition`.** (a) An error at the `Dep` (written above). (b) Compile it with the newest
   edition the toolchain supports, with a warning. Recommendation: (a). An edition changes syntax and lints, so (b)
   would compile code its author never checked.
