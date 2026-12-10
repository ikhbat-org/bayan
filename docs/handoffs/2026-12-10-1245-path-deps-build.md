# Brief (ccc): build local path dependencies

**Status:** open · **Release:** next patch after 0.5.1 · **Sources:** `docs/design/2026-12-10-local-path-dependencies.md`
(section *Spec text (owner picks)* and its *Questions left for the owner*, all decided 2026-12-10)

**Branch:** `feat/path-deps`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal

A package can depend on a sibling package by path: `Dep { name, path, rev }` in `package.byn`, imports written
`import lawh.kit.ui`, an optional `rev` pin the build checks, the override order `--dep` > `BAYAN_DEPS` >
`package.local.byn` > `package.byn`, the `--dep-unpinned` / `BAYAN_DEPS_UNPINNED` opt-out, capability bounds from the
consumer, the `dist` rules, and a read-only command that prints each dependency (transitive ones included) as
`name path rev`, which works before the dependency directories exist. Consumers waiting: Lawh demos and Midad
(`~/Developer/ikhbat.org/coordination.md` lines on path deps; not readable from the cloud, the doc quotes them).

## How

1. Read `AGENTS.md`, `docs/bayan-spec.md` §14, §19, §21.4, and the whole design doc above. The spec text, the
   diagnostics table, *Tests to add* and *Build notes* are the acceptance criteria. The *Decided 2026-12-10* paragraph
   under *Questions left for the owner* overrides anything earlier in the doc.
2. Copy the spec text into `docs/bayan-spec.md` at the sections it names, word for word, in its own commit.
3. Build it in the files *Build notes* names (`src/semantics/cli.byn`, `compile.byn`, `ctx.byn`, `effects.byn`,
   `src/driver/build.byn`, `dist.byn`, the CLI argument parser). Name the listing command after the existing CLI
   verbs; if no name fits, use `bayan deps` and say so in the report. Never guess an API or flag name that exists:
   grep for it.
4. Do the audit in the last *Build notes* bullet before the script walk lands, and report its table.
5. The two points marked *Settled during the build*: check them in the code, pick the conservative answer
   (the `rev` check covers C sources a dependency adds from outside `src/`; `as` stays reserved even if the data
   parser accepts it as a field), and state what you found.
6. Tests: every new diagnostic gets a `diag/` case, every runtime path a `run/` or `cli/` case, as *Tests to add*
   lists. Run only the selectors you touch: `bayan test tests/cases --only '<kind>/<class>/'`, plus the Bayān test
   blocks of the files you change. Expected files come from running the compiler (`BAYAN_UPDATE=1 ...`), never typed
   by hand.
7. Break-check each new rule: change the code so the rule no longer holds (change the file's length), see its case
   fail, restore with `git checkout --`.
8. Commits: source and case inputs in one commit, expected files in a separate commit whose message names the source
   commit's sha (the repo's pre-merge hook refuses a golden commit without a cause). Conventional prefixes, no AI
   attribution. Do not regenerate `bootstrap/bayan.c`. Add an entry to `docs/bayan-progress-log.md`. Push the branch.

## Report (last message)

The change by file, test counts per selector, each break-check and its result, the audit table, the two build-time
findings, the listing command's name, and anything left open.
