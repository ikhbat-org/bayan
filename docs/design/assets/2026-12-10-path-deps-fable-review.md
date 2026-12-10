Not verified: I could not find Lawh or Midad checkouts under `/Users/sy/Developer/ikhbat.org/`, so claims about their manifests and layouts rest on the doc. Checked in `dev-land`: `dist.byn:291-314`, `manifest.byn:782-789`, `effects.byn:319`, `cli.byn:165-176`.

## 1. Owner questions

| # | Pick | Why | Would change my mind |
|---|---|---|---|
| 1 `import lawh` | (a) | One mechanical rule, and (b) can be added later by also accepting `import lawh`, whereas shipping (a) and then making `lawh.lawh` an error breaks consumers. | Lawh has a populated entry module that Midad imports in most files. In that case decide (b) before the build, not "meanwhile (a), later (b)". |
| 2 Capability bound | (a) declared | It is checkable from manifests alone, and a widened dependency shows up as a manifest diff. | Lawh needs a capability for one optional module (say `.fs` for fonts) that Midad refuses to declare. |
| 3 Script capabilities | (a) unbounded | Nothing breaks, and package functions are still checked against their own list. | Scripts start being shipped or run in CI as a way round the bound. |
| 4 Private modules | (a) | There are two repositories and one owner. | A consumer the owner does not control, or registry deps. Adding `exports` after that is a breaking change, so decide it before the registry ships. |

## 2. Rules that are wrong or will hurt

- **Dirty check scope.** `git status --porcelain -- .` covers the whole dependency directory, so an untracked scratch file, demo output, or an unignored `.worktrees/` in Lawh fails Midad's build. Fix: scope it to `-- package.byn src`.
- **Ignored files.** They are "not checked" but would still be compiled if they sit under `src/`, which contradicts "what is built must be what `rev` names". Fix: add `--ignored` for `src`, or refuse ignored sources.
- **Live Lawh session with `rev` set.** Every Midad build fails, and the help says "drop `rev`", which means editing a tracked file that will get committed without its pin. The override cannot help because it keeps the rev check. Fix: a separate, explicit opt-out (flag or env) that skips the rev check and that `dist` refuses.
- **`check` and the language server.** A rev failure "stops" the compile, so Midad's editor would go blank whenever Lawh is dirty. `t26Compile` has no `process` or `env` effect (`cli.byn:172`), so the git check has to live in the driver anyway. Fix: say that rev failures block `build`, `run`, `test` and `dist`, and are a non-fatal diagnostic at the `Dep` for `check` and the language server.
- **Worktrees.** `../lawh` from `midad/.worktrees/x/` never resolves, so every invocation needs the override. Editors launched from the macOS GUI do not inherit shell environment, so the language server reading `BAYAN_DEPS` will not work there. Fix: a git-ignored local override file beside `package.byn`, or a fallback that resolves against the git common directory.
- **`--dep` command list.** It names `build`, `run`, `check` and `test` but omits `dist`, which exists with `--allow-dirty`. Fix: add it.
- **Mutable tags.** A moved or locally re-created tag passes silently. Fix: put the resolved sha in the build key and print it, or state that only a sha is a real pin.
- **Conflicting pins.** Two `Dep`s for one `name` with different `rev` surface as `depRevMismatch` on whichever is checked second. Fix: a distinct conflict diagnostic naming both manifests.
- **Unbounded dependency.** "Only a package with no list may depend on it" means Midad cannot declare `capabilities` until Lawh does. Fix: none to the rule, but sequence Lawh's `capabilities: [...]` first and confirm an empty list is legal.
- **Nearest `package.byn` for scripts.** This changes resolution and build keys for any existing script below a manifest; `tests/cases` holds 19 `package.byn` files. Fix: audit those before the build, and say where the upward walk stops (the repository root).
- **`BAYAN_DEPS` parsing.** Splitting on `=` and `;` is unspecified for paths that contain them. Fix: split on the first `=` and reject `;` in paths.

## 3. Decide before the build starts

- **Cloud clones.** The override says where Lawh is, but nothing says where to get it, since `Dep` has no URL. The setup script must duplicate `rev`, and it will drift. Either add a machine-readable deps listing command or accept the duplication explicitly.
- **`dist` with path deps.** `distReadSource` records only the consumer's commit. Decide whether `dist` requires `rev` on every path dep, records each dependency's commit, or both.
- **Rev-check cost.** Three git processes per pinned dep on every build. Confirm that is acceptable for `run` loops.
- **Prefix alias.** With no `as` field, `acme/ui` and `local/ui` can never coexist. Accept that now or reserve the field name.
- **Toolchain compatibility.** What happens when a dependency's `edition` is newer than the consumer's toolchain supports.
