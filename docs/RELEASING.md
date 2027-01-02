# Releasing Bayān

Version: 0.6.0-dev (matches `bayan --version`)

How a version is cut, checked, tagged, published; where the version and its docs live.

## Where the version lives

`VERSION` at the root is the source: `X.Y.Z` on a release commit, `X.Y.Z-dev` between releases. Its mirrors (`bayan_mirrors`, `scripts/release/version.sh`) are:

- `src/driver/main.byn`: `version`, what `bayan --version` prints;
- `tests/cases/out/dist.tree`: the `bayan dist` golden's `"compiler"` lines;
- `README.md`: the build example's `dist/<target>/<version>/bayan` path.

`bootstrap/bayan.c` is generated from `src/` by `scripts/selfhost/land.sh`; regenerate after a version change, never edit it.

The versioned docs (`bayan_header_docs`: `docs/bayan-spec.md`, `docs/bayan-grammar.md`, `docs/bayan-style.md`, `docs/DIAGNOSTICS.md`, `docs/STATUS.md`) open with:

```text
Version: X.Y.Z (matches `bayan --version`)
Revisions applied: 0001–0023
```

`Revisions applied` names the highest `docs/revisions/NNNN-*.md`; the range covers 0001 to it.

`docs/` has three doc kinds (`docs/decisions/2026-11-14-003-versioned-docs-and-provenance.md`), headers in the first ten lines:

| Kind | Docs | Header |
|---|---|---|
| Release | `bayan_release_docs`: header docs, this file, other maintained docs | `Version:` |
| Record | specs, plans, decisions, revisions, audits, progress log, proposals; laws as `release:`/`sources:` keys | `Status:`, `Release:`, `Sources:`; `Release:` is released, being built or `unscheduled` |
| Snapshot | `docs/export/`, `docs/misc/`, the design rounds, the Sūq reports and other dated notes | `Snapshot: <date>; not maintained. Current text: <path|none>` |

`bash scripts/release/set-version.sh <version>` writes `VERSION`, every mirror and release doc header, and prints each changed file.

## Generated docs

`docs/DIAGNOSTICS.md`, the keyword and stdlib rows of `docs/STATUS.md` and the spec index `docs/specs/README.md` are generated. Regenerate after changing `src/semantics/codes.byn`, a diagnostic page, `src/lexer/tokens.byn`, `src/parser/recover.byn`, `src/semantics/builtins.byn`, a spec header or the version:

```sh
bash scripts/docs/gen-diagnostics.sh --write   # docs/DIAGNOSTICS.md
bash scripts/docs/gen-status.sh --write        # docs/STATUS.md, between the <!-- generated: … --> markers
bash scripts/docs/gen-spec-index.sh --write    # docs/specs/README.md
```

All three generated docs are release docs: each generator writes the `Version:` and `Revisions applied:` header from `VERSION` and the highest revision; without `--write` it prints to stdout, sorted, undated.

<!-- prose-check: off -->
- `gen-diagnostics.sh` reads the diagnostic tables of `src/`, `scripts/docs/data/csharp-facts.tsv` (read once from the retired C# `DiagnosticCodes.cs`: its `// BYNnnnn is retired|reserved` comments and `// Reserved: round 4` block) and the hand-kept `docs/diagnostics-allocated.txt` (`plan|reserved|retired BYNnnnn Name-or-- note` per line: plan codes with no descriptor, reservations with none, retirements only in a page), and which `docs/diagnostics/BYNnnnn.md` pages exist. Edit `docs/diagnostics-allocated.txt` on a new allocation, reservation or retirement, then regenerate.
<!-- prose-check: on -->
<!-- prose-check: off -->
- `gen-status.sh` reads `src/lexer/tokens.byn` and `src/parser/recover.byn` for keywords, and `src/semantics/builtins.byn` (plus `src/semantics/callbacks.byn` and `src/semantics/listquery.byn`) for stdlib receivers and members.
<!-- prose-check: on -->
- `gen-spec-index.sh` reads each `docs/specs/NNN-*/NNN-spec.md` title and `Status:`, `Release:` and `Sources:` header lines, plus any plan, tasks and api files beside it. It fails on a Status that starts with none of `done`, `in progress`, `approved`, `open`, `deferred`, `draft`, `rejected` or `superseded`.

The feature, pattern, effect and unbuilt-keyword tables of `docs/STATUS.md` are hand-kept: change a status cell with the feature's status; `cut.sh` lists those in the CHANGELOG.

## What CI checks

The Linux job of `.github/workflows/ci.yml` (step "Docs and release script tests") runs `set-version.test.sh`, `cut.test.sh`, `scripts/docs/*.test.sh` and `bash scripts/docs/check.sh`; `package.test.sh` runs in step "Script tests" on Linux and macOS. `check.sh` prints one line per failure; among its checks, it fails when:

- (a) a release doc's `Version:` is not `Version: <VERSION> (matches \`bayan --version\`)`;
- (b) revisions do not run 0001 to the highest without gaps or repeats, or `Revisions applied:` is not the highest;
- (c) `docs/DIAGNOSTICS.md`, `docs/STATUS.md` or `docs/specs/README.md` differs from its generator;
- (d) a mirror's version differs from `VERSION`;
- (e) SPEC, GRAMMAR or STYLE has a `(not in A.B`/`(partial in A.B` tag whose `A.B` is not `VERSION`'s major.minor (`-dev` stripped);
- (h) a record doc lacks `Status:`, `Release:` or `Sources:` (a law, its `status:`, `release:` or `sources:` key), or its release is not a `## [X.Y.Z]` CHANGELOG version, `VERSION` or `unscheduled`; or a snapshot doc lacks `Snapshot:`;
- (i) a revision is not cited in `docs/bayan-feature-history.md`, or a numbered spec section has no `### §N.` row there (`scripts/docs/check-history.sh`).

So a new revision, a new diagnostic or a version change lands with its headers and generated docs in the same commit.

## Cutting a release

From `dev`, with `VERSION` at `X.Y.Z-dev` and `check.sh` passing.

A release ships from `main`, never from `dev` (owner, 2026-12-17). The release branch, cut from `dev`, reaches `main` only as a no-ff merge (the pull request's merge commit); the tag goes on that merge commit (`ship.sh tag`, a lightweight tag so GitHub shows the merge commit's Verified badge), and `main` then merges back into `dev` (step 9). A change `main` needs after the tag, such as a docs or site fix, takes the same road: a branch from `origin/main` (cherry-picked from `dev`, `-x`), a pull request with green checks, a no-ff merge; `dev` gets it from the next merge back. Nothing is pushed to `main` directly.

1. **Cut.** Re-check `docs/lessons/for-ai.md`: drop entries this release made untrue and update its `Last checked:` line. Then update `docs/bayan-roadmap.md` (states, order, the `State of `dev` at <sha>, <date>.` line); `cut.sh` refuses a roadmap dated before the previous release. Update the site pages too (`site/content/`: every page naming the release, `install.page` saying `The current release is Bayan X.Y.Z,`, `whats-new.page` titled `What's new in X.Y.Z`): GitHub Pages deploys `main` on every push (`.github/workflows/pages.yml`), so the site matches the release only if the release commit carries them; `cut.sh` refuses otherwise. After the merge to `main`, check the `pages` run deployed (`gh run list --workflow pages.yml --limit 1`). Write `changelog.d/summary.md`, the plain-language text the release notes open with: an opening sentence, then `### Highlights`, `### Before you upgrade` (breaking changes, or "Nothing.") and `### Known limits`; `cut.sh` refuses without it, puts it above the change list and removes the file. Then `bash scripts/release/cut.sh X.Y.Z`, which:
   - sets `VERSION`, mirrors and headers to `X.Y.Z`, `Revisions applied` at the highest;
   - regenerates the generated docs;
   - turns `## [Unreleased]` in `CHANGELOG.md` into `## [X.Y.Z] - <today>`, leaving `[Unreleased]` empty;
   - adds `### Revisions` (revision files since the last `v*` tag, the highest `vA.B.C` below `X.Y.Z`, reachable or not) and `### Status changes` (the hand-kept `docs/STATUS.md` rows whose status cell changed or that are new since it).

   It fails, before touching the CHANGELOG, if a tracked file still contains the previous `-dev` version (such as `1.2.0-dev`); prints each changed file and the new section; never commits, tags or pushes.
2. **Regenerate `bootstrap/bayan.c`** with `scripts/selfhost/land.sh`, so the bootstrap compiler reports the new version.
3. **Review.** Read the CHANGELOG section, its summary first. Run the tests, `bash scripts/docs/check.sh` and the memory gate (`bash scripts/release/memory-gate.sh`, `docs/memory-leaks.md`).
   **Fil-C gate.** Every release goes through Fil-C first (owner, 2026-12-05; decision 020): on a Linux x86_64 host with
   Fil-C (wp1's Debian WSL; `bash scripts/hardening/install-filc.sh` installs the version pinned in
   `scripts/hardening/versions.env`), build the candidate commit and run
   `BAYAN_EXE=<its stage-1 driver> bash scripts/hardening/filc.sh`. The release waits until it exits 0: 0 findings and
   every case built under Fil-C (a case listed as `unbuilt` was never checked). A finding is a memory-safety bug: fix it with a `run/` case, or hold the release (the owner's call). A case that exits
   133 with `filc user error: abort() called`, where it expects 134, is not a finding. The `run/extern-c-*` cases are
   excluded and listed as such: their asm labels bind the raw C symbol, past Fil-C's own symbol names (spec 023). Fiber
   cases run under Fil-C's thread-per-fiber backend (`BYN_FIBER_THREAD`, Plan 030), so any case that reaches the fiber
   stub is reported as `fibers unchecked` and fails the gate. A `<case>.filc-slow` sidecar (one-line reason, may be
   empty) excludes a case too slow for Fil-C's runtime (the 2,000-iteration leak shapes); the ASan/LSan leak-shape gate
   covers it, and the row reads `excluded <case> (too slow under Fil-C: ...)`.
   **Race gate.** Every release runs ThreadSanitizer over the threaded cases (Q1439): on a Linux x86_64 host, build the
   candidate commit and run `BAYAN_EXE=<its stage-1 driver> bash scripts/hardening/sanitize.sh --tsan` (the `run/` cases whose
   sources name `.compute` workers, channels, `Arc`, atomics or locks, and the runtime tests). The release waits until it exits
   0. Exit 3 is a report: a data race or other misuse, to fix with a `run/` case or to hold the release (the owner's call).
   Exit 1 means a program failed or was not checked. The runtime tells TSan each fiber switch, so it judges accesses of
   different threads only; a race the program never runs is not found, so a new thread-crossing feature brings its own cases
   (`docs/bayan-dev-process.md`).
   **Leak ratchet.** The `leak-check` job compares each case's leaked bytes with `scripts/hardening/lsan-ratchet.tsv` and uploads
   the measured table as the artifact `lsan-measured`. Seed or raise rows from that CI artifact, never from wp1 (decision 029). A
   `# skip <key>` line exempts a stress case whose bytes are a memory ceiling, not a leak.
   **Fuzz gate.** Every release runs fixed-seed campaigns of `tools/fuzz/owner-fuzz.byn` and `tools/fuzz/region-gen.byn`
   (Plan 062 Stage 0.4): on a Linux test host under a memory cap (never on the working machine), build the candidate commit
   and run `BAYAN_EXE=<its stage-1 driver> bash scripts/hardening/fuzz-gate.sh` (default `--seed 7`, `--owner-count 50`,
   `--region-count 200`). The gate runs `tools/fuzz/owner-fuzz.byn` under ASan, LeakSanitizer and the ownership verifier,
   then checks `tools/fuzz/region-gen.byn` (`region` and `--tasks` families) through `tools/fuzz/region-gen-check.sh` for
   byte-identical generation and expected diagnostics only. The release waits until it exits 0 (0 findings, 0 unexpected
   diagnostics, 0 harness failures); a finding is a memory-safety or region-checker bug to fix with a `run/` or `diag/`
   case, or to hold the release (the owner's call).
   **Shape matrix gate.** Every release runs the Plan 062 Stage 1 shape matrix (`tools/fuzz/shape-matrix.byn`) across
   *held × where × how × control flow × end* with safe twins under ASan+LSan and ThreadSanitizer (pass `--shape-matrix` or
   `--only-shape-matrix` to `scripts/hardening/fuzz-gate.sh`, or run `BAYAN_EXE=<stage-1 driver> $BAYAN_EXE run
   tools/fuzz/shape-matrix.byn -- --safety-only` on a Linux test host under a memory cap). The gate requires 0 unapproved
   accepted unsafe programs (holes) and 0 ASan/TSan findings on safe twins, counts false rejections, and tracks named
   owner-approved exceptions (Q1439 until 0.6.0).
4. **Cut and commit.** `bash scripts/release/ship.sh cut X.Y.Z` runs `cut.sh --check`, cuts `release/X.Y.Z` from `dev`,
   runs `cut.sh`, regenerates `bootstrap/bayan.c`, runs `check.sh` and `bootstrap-check.sh`, and commits as up to three
   commits (release, expected output, bootstrap). The `release/X.Y.Z` pull request into `main` (step 5) is the single
   verification gate, running `ci.yml` and the `release.yml` dry run once; by default `cut` skips prior `dev` gate checks
   and remote preflight. Pass `--preflight` to run `preflight.sh --host bt01` during `cut` (wp1's Git Bash preflight is a
   manual check since decision 035: `scripts/hosts/run.sh --host wp1 check`), or `--require-dev-gates` to enforce prior green
   `dev` runs from `bash scripts/release/ship.sh gates X.Y.Z [--rc N]` (which needs local `dev` equal to `origin/dev`). One
   substitute exists when GitHub has no free macOS machine: if all that the newest `ci.yml` run lacks is macOS golden shards
   GitHub canceled before giving them a runner, run `bash scripts/release/ship.sh local-ci <run-id>` on an Apple silicon Mac
   within a day of the run (it uses the compiler that run built). It runs only those shards, one at a time under a 24 GB
   memory cap (`LOCAL_CI_MEM_MB`), and records each pass; `merge-release` (and `cut --require-dev-gates`) then accepts the
   run, as long as `main` has not moved for a pull request run. A job that started and failed, any other job, and
   `release.yml` always need GitHub's own green result.
5. **Dry run.** Push `release/X.Y.Z` and open a pull request into `main` (`bash scripts/release/ship.sh dry-run X.Y.Z`; `--dispatch` also triggers a `workflow_dispatch` dry run for `X.Y.Z-rc.N`). Every pull request into `main` runs `ci.yml` and `release.yml` as a dry run (including all six verification gates: `memory-gate`, `leak-check`, `filc`, `editor-gate`, `laws`, and `ddc`), and the tag push reuses that green dry run by tree hash: a tag whose tree differs from the dry-run tree fails `gates-reuse` and needs a new dry run. Once PR checks are green, merge into `main` (`bash scripts/release/ship.sh merge-release X.Y.Z`; it finds the open PR whose head is `release/X.Y.Z`, else `chore/release-X.Y.Z`, or take `--pr N`). It works from any checkout: it never switches your branch, and fast-forwards a local `main` only when that is not checked out in another worktree.
6. **Tag** `main` with `vX.Y.Z` and push the tag (`bash scripts/release/ship.sh tag X.Y.Z` verifies `VERSION`, the absent tag and a green dry run for `origin/main`'s tree first, tags that commit, and works from any checkout or worktree; a local `main` must equal `origin/main` or be fast-forwardable to it).
7. **The workflow.** The tag starts `.github/workflows/release.yml`:
   - `package.sh check-tag` refuses a tag that is not `v` + `VERSION`, or a prerelease `VERSION`; `scripts/docs/check.sh` refuses a `VERSION` its mirrors do not match;
   - each target builds the self-hosted compiler (stage 1 from `bootstrap/bayan.c`, stage 2 from `src/driver`), smoke-tests `--version` and packs `bayan-X.Y.Z-<target>.tar.gz` (`.zip` on Windows); binary and `README.md` at the root, docs under `share/doc/bayan/`: `SPEC.md`, `GRAMMAR.md`, `STYLE.md`, `DIAGNOSTICS.md`, `STATUS.md`, `CHANGELOG.md`;
   - the six verification gates (`memory-gate` on Linux and macOS, `leak-check`, `filc`, `editor-gate` on Linux, every enacted law's full tier in `laws`, and `ddc`) run on the dry run (`pull_request` or `workflow_dispatch`), not again on the tag push: the tag's `gates-reuse` job runs `scripts/ci/release-gates-green-for-tree.sh` and passes only when a green `release.yml` dry run exists for the exact tagged tree;
   - a red R27 run (diverse double-compiling) means its environment changed (SDK download, runner image): fix that and re-run; the release is not broken (decided 2026-11-17);
   - the release job adds `bayan-X.Y.Z-docs.tar.gz` (the six docs plus every other release doc at its `docs/` path, including `specs/README.md` and `bayan-feature-history.md`, under `bayan-X.Y.Z-docs/share/doc/bayan/`) and `SHA256SUMS`, and opens a draft GitHub Release with the CHANGELOG section as notes; while the major version is 0 it is a prerelease (`package.sh release-flags`; user, 2026-11-14).

   Publishing the draft is a manual step.
8. **PDFs.** The release workflow's `docs` job builds `bayan-manifesto-X.Y.Z.pdf` and `bayan-book-X.Y.Z.pdf` (`scripts/release/docs-pdf.sh`) and the release job attaches them to the draft; check they are there, then publish the draft (a pre-release while the version is below 1.0). By hand, if the job could not: `bash scripts/release/docs-pdf.sh` (needs Chrome, named by `CHROME`; `BAYAN` names the compiler running the book's examples, default the `HEAD` CLI of `scripts/pinned-bayan.sh`) and attach the two files from `dist/`.
9. **Next dev version.** `bash scripts/release/next-dev.sh X.Y.(Z+1)` (or the next minor) sets `VERSION`, the mirrors and headers to `-dev`, and regenerates the generated docs. `bash scripts/release/ship.sh next-dev X.Y.(Z+1)` does this on `dev`: it merges `origin/main` (a conflict stops it at `merge-main` with the merge aborted), runs `next-dev.sh` and the docs check, then makes three commits, as `scripts/ci/golden-commit-check.sh` (pre-push) refuses golden files mixed with others: `chore: start X.Y.(Z+1)-dev` (all but expected files and `bootstrap/`), `test: expected output for X.Y.(Z+1)-dev (cause: <sha of the first>)` (only expected files and the `tests/cases/FREEZE.tsv` that `freeze-check.sh --write` refreshes, if any), and `chore(bootstrap): regenerate for X.Y.(Z+1)-dev`. The regeneration runs on the host named by `PRE_PUSH_HOST` or `git config bayan.prepushHost` (`scripts/hosts/run.sh --worktree ... regen`), else locally; one with no change commits empty with a `Bootstrap-unchanged:` trailer. The result is checked with `freeze-check.sh HEAD` and `golden-commit-check.sh` before the push.

## Known limits

Until the per-phase arenas finish (Q31), the stage-2 build of `src/driver` peaks at 1.69 GB (macOS, 2026-11-14; 2.94 GB on 2026-11-12). `scripts/release/package.sh notes` prints that line after the CHANGELOG section, so every release carries it.

## Archive

Git tags are the archive: a release's docs are the files at its `vX.Y.Z` tag and its `bayan-X.Y.Z-docs.tar.gz`; past versions are not in the repo. `docs/export/` is a dated snapshot (f2d6998b), not shipped; `check.sh` checks only its `Snapshot:` line.
