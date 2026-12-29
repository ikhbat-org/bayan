# How Bayān moves from idea to release

Snapshot: 2026-12-05; updated when the process changes. Current text: this file

The process as it runs on 2026-12-05. Rules behind each step are in `docs/bayan-contributing.md` and `docs/RELEASING.md`;
this page shows how they fit together. Proposed changes: `docs/design/2026-12-05-dev-process-review.md`.

Visuals (open in a browser):

- `docs/assets/dev-process/2026-12-05-dev-process.html`: one change, the release gate, the work streams, which machine
  does what.
- `docs/assets/dev-process/2026-12-05-build-day.html`: the 12-04/05 build day: the 26 merges into `dev`, where the
  hours went, measured wall times.

## 1. One change, from decision to `dev`

1. **Owner decision.** Open questions go to Neon first (context and goal), then to the owner in plain language with
   examples, Neon's pick and the agent's.
2. **Spec → plan → tasks** in `docs/specs/NNN-*/` for work that outlives a session; plan mode and `docs/plans/` for
   smaller work. Laws are drafted as `proposed`; the owner enacts them.
3. **Writer.** A worker in its own worktree and branch, auto-committing, held to the task's criteria.
4. **Gate.** A reviewer checks the branch against the criteria, up to 3 rounds; unmet items go back to the writer.
5. **Land** (`scripts/selfhost/land.sh` for spec 010 work, the same bar elsewhere): 0 HIGH and 0 MEDIUM findings;
   LOWs go to `work/todo.md` naming the task that fixes them. Source and goldens are separate commits.
6. **Checks before the merge:** touched laws (`laws-check.js --run`), structure audit, `bootstrap/bayan.c` regenerated.
7. **Merge `--no-ff` into `dev`.** The agent never pushes `dev`, `main` or tags.
8. **Full runs off the Mac:** wp1 (Debian WSL) runs the full Linux suite, wlt1 the Windows goldens.
9. **Review watermark:** `/code-review low --fix` over the merges not yet reviewed; fixes go through steps 3–7.
10. **`ci.yml` steps locally** (Mac bash 3.2, the VM, wp1) before the agent says "ready to push".
11. **Owner pushes:** `scripts/ci/open-dev-pr.sh` opens the `dev` PR; CI runs once on it (a push to `dev` starts no run).

Every runtime feature gets a `run/` case and every diagnostic a `diag/` case; expected files come from the
implementation (the frozen `csharp-final` tag for ported work), never typed by hand.

A feature that lets a value or a place cross threads (a new way onto a worker, a new shared type, a new borrow a task may
hold) lands with both: a `diag/` case for each way it must refuse, shown to fail with the check disabled, and a `run/` case
that exercises it on two threads, which the race gate (`sanitize.sh --tsan`, `docs/RELEASING.md`) runs.

## 2. Release

1. Roadmap and site pages name the new version (`cut.sh` refuses stale pages).
2. `cut.sh X.Y.Z`: `VERSION`, mirrors, the `CHANGELOG` section.
3. Bootstrap regenerated; stage 1 prints the new version. Version goldens in their own commit.
4. Fil-C gate on wp1 (0 findings), the race gate (`sanitize.sh --tsan`, exit 0) and the memory gate (`docs/memory-leaks.md` *Release gate*) on the release sha.
5. Owner: PR to `main` (merge commit), `release.yml` dry run with `X.Y.Z-rc.N`, then the tag.
6. `release.yml` builds the three targets, runs laws and ddc, drafts the release; Pages update from `main`.
7. After the release: download, verify, install to `~/.local/opt`, relink `bayan` and `bayan-lsp`.

The agent prepares everything up to step 5; push, tag and publish stay with the owner.

## 3. Which machine does what

| Machine | Does |
|---|---|
| Mac (orchestrator) | plans, writers, gates, landing; only the test classes a change touches; `ci.yml` steps on bash 3.2; docs, site, the release commit. Never full suites |
| wp1 (Debian WSL on Windows) | full Linux suite, 020 traced record runs (`strace`), Fil-C, golden bound, mutation recordings, the Windows `bayan` part. 15 GB WSL cap, ≤16 workers |
| wlt1 (Windows laptop) | Windows golden shards, full runs on `dev`; pushes work branches through `gh` when the owner asks |
| bayan-test01 (VM) | fastest Linux host for `ci.yml` step replays; 120 GiB disk, 7 GiB RAM |
| GitHub Actions | `ci.yml` on the `dev → main` PR and on `main`; `authors` on every push; `laws-nightly`, `result-cache-nightly`; `ddc` weekly; Pages on `main`; `release.yml` on a tag |

Every remote run starts with a disk check (30 GB floor).

## 4. Measured wall times (12-03 to 12-05)

| Step | Where | Wall time |
|---|---|---|
| Full Linux suite | wp1 | ~40–60 min |
| Windows goldens, one laptop | wlt1 | ~4.5 h |
| PR CI, 43 jobs | GitHub Actions | 81, 81, 106 min |
| Golden-bound check | wp1 | ~1.5 h |
