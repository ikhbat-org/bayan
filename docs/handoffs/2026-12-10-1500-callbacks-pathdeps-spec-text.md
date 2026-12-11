# Brief (ccc): spec text for the owner's callback and path-deps picks

Status: open
Release: unscheduled
Sources: docs/design/2026-12-10-stored-callbacks-options.md, docs/design/2026-12-10-local-path-dependencies.md, docs/design/assets/2026-12-10-callbacks-fable-proposal.md, docs/design/assets/2026-12-10-callbacks-neon-reconcile.md, docs/design/assets/2026-12-10-path-deps-fable-review.md

**Branch:** `docs/callbacks-pathdeps-text`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal
Text only, no code. Write the owner's 2026-12-10 decisions into two design docs so each is ready to paste into `docs/bayan-spec.md` and to build from. Do not edit `docs/bayan-spec.md`.

## How
1. Read `AGENTS.md`, then the five files under *Sources*.
2. **Callbacks**: add a section `## Spec text (owner picks, round 2)` to `docs/design/2026-12-10-stored-callbacks-options.md`. Owner decisions:
   - Earlier: callbacks are option C (typed index into a table), handlers are `Owned<dyn I>`; closures later.
   - Now: adopt Fable's rules from the proposal asset (one runtime registry; `reserve` → `Registration<U>`; generation-checked keys, an unexpected mismatch panics, tombstones return `else:`; key types `ScopedKey`, `UnregisterKey`, `NotifyKey`, `OnceKey`, `PermanentKey`, `PostKey<P>` plus `CallbackNotify`; depth counter with deferred drop, nested `ref this` panics; owner-thread only with `PostKey` marshalling; registry closes at exit with a leak report, no `dispose` at exit; `Owned` records its allocator and tokens borrow its region; `Io.Hosted` with `wake()` / `Io.turn()`).
   - (e)1: a private runtime table, not the §9.6 Pool/Handle (T3.9) first. (e)3: handlers reach the app by `trySend` on a channel first; a depth-0 borrow accessor later if needed. (e)5: `Registration` gains `replace(move handler)` (in-place slot swap, no C call); bare reassignment of a registration is documented as a hazard.
   - Record (e)2, (e)4, (e)6, (e)7 as consequences/limits, as the Neon reconcile says.
   - Fix the three inconsistencies the Neon reconcile lists in its section 4 (PostKey with notify, a `closing` slot state while depth > 0, 32-bit targets' key layout); say which way each was resolved.
   - Mark the doc's earlier option-C FFI paragraph (app-owned table passed by index) as superseded.
   - Diagnostics table (`BYN2xxx (next free)`), test list (diag/, run/, runtime C tests), and the task list for 023 that this implies, in build order.
3. **Path deps**: amend the section `## Spec text (owner picks)` of `docs/design/2026-12-10-local-path-dependencies.md` in place. Owner decisions:
   - Q1–Q4: all (a), as the doc's "implemented meanwhile" text says; move them from *Questions left* into the text as decided.
   - A git-ignored local override file beside `package.byn` (propose the name, e.g. `package.local.byn`, and its format: `name → absolute or relative path`, relative to that file) that `build`, `run`, `check`, `test` and the language server read; precedence flag > `BAYAN_DEPS` > local file > `package.byn`. `dist` ignores the local file? Decide conservatively (dist refuses to build when the local file overrides a dep) and list it under questions.
   - An explicit per-dependency opt-out of the `rev` check for live editing (`--dep-unpinned <name>` and an env form): prints a warning, `dist` refuses it.
   - Rev failures stop `build`, `run`, `test`, `dist`; for `check` and the language server they are a diagnostic at the `Dep` and the compile continues.
   - Apply every fix in the Fable review's section 2 that needs no owner decision: dirty check scoped to `-- package.byn src` with ignored files under `src` refused; `dist` in the `--dep` command list; the resolved sha goes in the build key and is printed (a tag is not a real pin; say so); a distinct conflicting-pins diagnostic naming both manifests; `BAYAN_DEPS` splits each entry on the first `=` and rejects `;` in paths; where the upward `package.byn` walk for scripts stops (repository root) and an audit item for the 19 `package.byn` files under `tests/cases`.
   - Fable's section 3 items (cloud clone fetch source, `dist` recording dependency commits, rev-check cost, prefix alias, newer `edition`): pick the conservative option for each, write it in, and list them under *Questions left for the owner* with a recommendation and both picks in plain language.
   - Update the diagnostics table and test list to match.
4. Run `bash scripts/docs/check.sh`; it must pass. Commit (conventional prefix `docs:`, no AI attribution) and push the branch. Add one entry to `docs/bayan-progress-log.md`.

## Report (last message)
What each doc gained, the questions left for the owner, and the docs check result.
