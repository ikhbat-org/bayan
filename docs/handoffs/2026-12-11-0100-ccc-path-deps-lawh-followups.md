# Brief (ccc): path-deps follow-ups from Lawh's smoke test
Status: open
Release: unscheduled (in 0.5.2 if it lands before the tag; owner 2026-12-10: the tag waits for FFI and path deps)
Sources: work/todo.md (the two "Path deps (Lawh smoke test 2026-12-10" / "An entry directory that holds its own
`package.byn`" lines), ~/Developer/ikhbat.org/coordination.md Open line "lawh → bayan: FYI … smoke test of feat/path-deps",
docs/bayan-spec.md §5.2 (project dictionary / grammar), §19.1–19.3, §21.4 (layout)

**Branch:** `fix/path-deps-lawh-followups`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

Written 2026-12-11 by the main session. The main session cannot see your screen; it reads only what you push. Push
after every step.

## Goal

Path dependencies (`Dep { name, path, rev }`) are on `dev`. Lawh's smoke test found two problems; fix both.

1. **A dependency's files are linted with the consumer's grammar.** A consumer that depends on `local/lawh` gets 109
   BYN5014 warnings for words Lawh declares in its own `package.byn` `grammar` block (`border`, `inline`, `flex`…);
   `bayan check src` inside Lawh prints 0. Each package's files must be checked against that package's own grammar
   (its own `package.byn`), never the consumer's. Find where the grammar/naming lints pick the dictionary (search
   for BYN5014 and the `grammar` manifest field under `src/driver/` and `src/semantics/`; std modules are already
   exempt from the naming lints, see `scripts/ci/std-naming-lints.test.sh`, so there is a per-module switch to
   follow). If the dependency's grammar cannot be passed through without a design choice, the conservative
   fallback is: a dependency's files get no grammar/naming lints in the consumer's build (as std), and say so in the
   report as question PDF-1.
2. **An entry directory holding its own `package.byn` fails with a parse error.** `demo/window/{package.byn,main.byn}`
   built as an entry gives BYN1012 at `package.byn:1:1`, because the manifest is read as a module source. Never
   compile a file named `package.byn` (nor `package.local.byn`) as a module source. If the layout (§21.4) then
   still refuses this shape, the error must name that rule (which directory it expected) instead of a parse error;
   if the shape builds once the manifest is skipped, it builds. Say which in the report.

## How

1. Read `AGENTS.md`, `docs/bayan-spec.md` §5.2, §19.1–19.3, §21.4, `src/driver/deps.byn`, and the `dep-*` cases under
   `tests/cases/diag/` and `tests/cases/run/` for the fixture shape (a consumer package plus a dependency tree).
2. Fix 1, with cases: a `run/` or `diag/` case where a dependency declares a grammar word the consumer does not and
   the consumer build shows no BYN5014 for it; a second where the consumer's own file using that word still gets
   BYN5014 (the consumer's grammar did not widen).
3. Fix 2, with a case: an entry directory holding `package.byn` beside `main.byn` (and one with
   `package.local.byn`), expected output per what you found in Goal 2.
4. Expected outputs come from the compiler (`BAYAN_UPDATE=1 bayan test tests/cases --only '<kind>/<class>/'`), never
   typed by hand. Source, test inputs, expected outputs and `bootstrap/` regeneration go in separate commits; an
   expected-output commit names its cause sha. Never put a non-expected file in an expected-output commit (the
   golden-commit check refuses it).
5. Break-check each fix: revert it (change the file's length), see its new case fail, restore with `git checkout --`.
6. Run `bayan test tests/cases --only 'diag/'`, `--only 'run/'`, `--only 'cli/'`; regenerate `bootstrap/` last
   (`scripts/selfhost/land.sh` describes how: stage 0 builds stage 1, stage 1's `--emit-c --mode safe` output is
   `bootstrap/bayan.c`), then `bash scripts/ci/bootstrap-check.sh`.
7. Update `work/todo.md` (strike or remove the two lines, citing the branch), `CHANGELOG.md` Unreleased *Fixed*,
   and `docs/bayan-progress-log.md`. Commit (conventional prefix, no AI attribution), push.

Questions go in the report numbered PDF-n, with the conservative choice implemented meanwhile.

## Report (last message)

The change per goal, the cases added, test counts per selector, both break-check results, which way Goal 2 went,
and any PDF-n questions.
