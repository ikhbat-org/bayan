# Bayān 0.5.9 worker integration — 2026-12-24

Status: continued on `fix/059-finish`
Release: 0.5.9
Sources: the six merged branches and their worker reports

Collected on `integrate/059-worker-handoff`, based on `dev` at `de332f3703`. There are six `--no-ff` merges. `dev`, the original worker branches, and their worktrees were not changed. Nothing was pushed. This branch gathers work for review; it is not ready to land or release.

## Complete worker deliverables

“Complete” means the worker delivered its assigned implementation or report, not that the combined branch has passed release gates. `61c43c9a9c` is the collection tip before the two interrupted worker patches.

| Merge | Source and deliverable |
|---|---|
| `6a3acb9957` | `fix/059-review`: child signal masks and interrupt cleanup; `if let`/`while let` borrow lifetime and `catch own` fallback ownership. The source branch reported focused cases, macOS runtime tests and a self-build. |
| `92d2d724cf` | `feat/059-try-prefix`: initial parameter-label and prefix `try` implementation and fixtures (Q1421/Q1422). The review follow-up below is unfinished. The six workers `builder-ig3l`, `builder-nu5r`, `builder-vj0k`, `lead-gf46`, `lead-idp6` and `lead-ilfy` all point here; they have no separate commits to merge. |
| `59706ba233` | `feat/next-asks`: `lead-g15v` (exclusive rename/create, directory sync, bulk macOS entries, file info, links, xattrs, APFS clone); `lead-jer6` (`std.text` Unicode case, folding, normalization and graphemes); `lead-bnzc` (moved heap list/map buffers cross tasks and channels without a deep copy; owning values can leave a mutex guard); `lead-qa33` (`bayan bundle --dev` and error-case `e.name`). Worker reports have focused results and platform limitations. |
| `61c43c9a9c` | `docs/059-audit`: guide, reference, cookbook and diagnostic corrections (`builder-nk0m`, `builder-mxsv`, `builder-9lqz`); `lead-plmy`'s [open questions brief](../design/2026-12-24-open-questions-brief.md). The brief is complete; its decisions are not. |

## Incomplete worker patches merged for continuation

| Merge | Source | What remains |
|---|---|---|
| `536f73fcf7` | `worker/lead-z05l` at `70bddfa31d` | Worker hit its usage limit without a completion report. Two BYN2802 regressions now cover the generic-instantiation panic and silently reordered labels from the [earlier handoff](2026-12-24-release-059.md). Review and test the remaining label binding, overload selection and prefix `try` cleanup changes. The merge kept the named `Fs` option dispatch and the instance-aware overload lookup. |
| `7739a44c5e` | `worker/lead-v0v8` at `29ad57b9bd` | Worker hit its usage limit after committing source changes, before a completion report or regression fixtures. Check its attempted fixes for review findings 3–6: moved closure captures, copied owning state payloads, `switch move` of copied errors and handles used after close. The merge kept both state invalidation and the mutex-guard transfer rule. Findings 7–8 were outside that patch. |

Read worker reports in `~/.pi/workers/jobs/<id>/result-*.md`; `lead-v0v8/result-2.md` is the review that defines the finding numbers. Start on `61c43c9a9c` if validating the completed work separately from the interrupted patches.

## Preserved separately, not merged

- `archive/worker-lead-api-iwe0` (`f4b4d53a79`) snapshots 72 uncommitted emitted-C fixtures from the older unique-Arena worktree. That worker's committed source and fixtures are already reachable from `dev`; the additional generated drafts were not validated against 0.5.9.
- `archive/worker-byn3004-lent-take` (`00c2f296ec`) snapshots six uncommitted files from the old 0.4.3-era worktree. Review the change against current ownership semantics before porting. Both original worktrees are unchanged.
- `release-fix/058-integration` holds nothing that is missing: its `src/` and `runtime/` equal the released `v0.5.8` except for the version string (checked on 2026-12-24), so the train landed squashed (`8157756386`), and `v0.5.8` is in `dev`. Only the commit history is separate. The earlier `neon/*` alternatives remain on their own refs.
- Other non-ancestor worker refs were not reapplied: regex embedding and harness research have patch equivalents; the mutation runner, ownership-gap and Windows `Fs.entries` work landed in revised form. See `3929059777`, `d5775363ae`, `b368ff463d`, and `51a7fe1cbf` for the latter landings.

## Verification and landing

- Bootstrap regeneration on wp1 passed (`aa87ceed0f`), including a compiler self-build and refreshed runtime copies. Bootstrap freshness now passes.
- 37 distinct focused cases passed on wp1, including the two new BYN2802 regressions. The complete `emit/run-c` case initially failed on the stale digest; it passes with the regenerated 937-entry digest (`6cfa07fc77`). This does not validate the full golden suite.
- Freeze and golden-commit history checks pass. API index, libc inventory, printer boundary and inventory checks passed at the merge. `git diff --check` passed outside expected-output whitespace in imported fixtures.
- Finish review and regression coverage for the interrupted patches. Then run the full Linux/Windows, runtime and release gates on the resulting exact SHA. No compiler build, golden run or suite was run on mb1. Follow the project landing procedure rather than merging this collection directly into `dev`.
- Still open: the debug ownership table race, Q1320 writable-view invalidation, and the Windows `bayan clean` link-following risk. See the earlier release handoff for the spec 038 renumbering and the decision brief for owner questions. No coordination ask was closed by this collection.
