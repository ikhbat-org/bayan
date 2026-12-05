# Development process review (Neon, 2026-12-05)

Snapshot: 2026-12-05; not maintained. Current text: `docs/bayan-dev-process.md`

Status: proposal. Nothing here is decided until the owner says so; the owner's choices go into
`docs/plans/2026-12-03-024-ci-speedups.md` (CI items) or a new plan (process items).

The owner asked Neon (Gemini) on 2026-12-05 how to shorten the path from a change to a release, after a day in which
020's Windows goldens on wlt1 held the merge to `dev` for about 4.5 hours. Neon answered in five rounds. This file
compiles the answers, checks each against the repo and the standing decisions, and lists what needs an owner call.
The process as it runs today is in `docs/bayan-dev-process.md`.

Neon's code, kept verbatim as reference (`.txt` so nothing runs or lints it), is in
`docs/design/assets/2026-12-05-dev-process-review/`:

| File | What it is |
|---|---|
| `verify-push.sh.txt` | push wrapper that only writes `refs/heads/verify/<topic>-<sha8>` |
| `ci-trigger-patch-first.yml.txt` | first `ci.yml` sketch (written before Neon saw the 43-job matrix) |
| `ci-patch-full.yml.txt` | second `ci.yml` patch against the 43-job matrix |
| `prune-verify.yml.txt` | scheduled workflow that deletes old `verify/*` branches |

## What Neon measured from our docs

- 020's Windows goldens on one laptop (wlt1): about 4.5 h, plus a 3.5 h run stopped in error.
- PR CI (`ci.yml`, 43 jobs, sharded): 81, 81 and 106 min.
- Of the 26 merges into `dev` between 12-04 08:42 and 12-05 10:47, 13 were `docs/` and 4 `chore/`.
- Local `dev` was 139 commits ahead of `origin/dev`.

## The recommendations, checked

| # | Neon's recommendation | Checked against the repo | Verdict |
|---|---|---|---|
| 1 | Push throwaway `verify/<topic>-<sha>` branches so CI gives the Windows proof (~80 min) instead of wlt1 (~4.5 h) | Memory allows the agent to push work branches; tonight's instruction was "no push". `ci.yml` today runs on `push: [main]`, `pull_request`, `workflow_dispatch` | **Owner call** (Q1 below) |
| 2 | Start wp1 and wlt1 at the same time, not wp1 then wlt1 | No rule orders them; the order on 12-04/05 was habit | Adopt now |
| 3 | Heartbeat file for remote runs so a slow run is not taken for a hang | `tmp/020/win-parts.sh` prints only at the end; the mutation runs already have a progress file and a stall alert (memory) | Adopt: same pattern as the mutation runs |
| 4 | Defender exclusion on wlt1 | Already done: `C:\home\code` is excluded | Nothing to do |
| 5 | Run `/code-review low --fix` before the full runs, so a review fix does not make a finished run stale | Today the review runs after wp1/wlt1; a fix then needs another run | Adopt: review right after the merge into `dev`, full runs after the review fix |
| 6 | Stop replaying `ci.yml` locally (Mac bash 3.2 + VM + wp1) when CI runs it anyway | The local replay exists because a CI failure after the owner's push costs a day (memory: CI steps locally before push). With rec. 1 the replay is CI itself | Depends on Q1 |
| 7 | Docs-only lane: no bootstrap regen, laws, review or golden shards for `docs/` branches | Docs-only merges already land ungated (decision 11-20). Bootstrap regen on a docs-only branch changes nothing (`bayan.c` is generated from `src/`). Golden shards on docs-only PRs: plan 024 step 4 | Mostly in place; CI part is plan 024 step 4 |
| 8 | Batch docs edits on one branch instead of 9 small merges | Our rule is one branch per change, merged when done | Adopt for runs of small docs edits in one session |
| 9 | Regenerate bootstrap only when it changes | Regeneration is deterministic; when `src/` did not change, the result is byte-identical and nothing is committed. `bootstrap-fresh` in CI checks it | Nothing to do |
| 10 | Release: run Fil-C and `memory-gate.sh` in parallel; Fil-C once, on the release sha | The release commit changes `src/` (version string) and `bootstrap/bayan.c`, so the dev-sha run does not cover it; the two gates share nothing | Adopt parallel; keep the release-sha run, drop extra dev-sha runs |
| 11 | Fil-C in nightly + release preflight; on PRs only when C codegen or runtime change | Open question from spec 013 | **Owner call** (Q3) |
| 12 | Turn on the 020 result cache on wp1, wlt1 and CI (`actions/cache`) | Spec 020 R13: a release, the nightly, laws, the pre-push gate and any merge to `main` run with reuse off and a test proves it. CI on the `dev → main` PR and on `main` must stay off. Host stores are never copied (R21), so an `actions/cache` store shared between runs needs a spec change. Local wp1/wlt1 runs may use `BAYAN_RESULT_CACHE=on` today | Adopt on wp1/wlt1 for writer-loop runs; CI part conflicts with R13/R21 |
| 13 | Fold golden-bound measurement into the main wp1 run | The 1.5 h pass on 12-05 was a one-off check of a bound fix, not a routine step | Nothing to do |
| 14 | Push smaller batches more often (per feature or daily) | Pushes are the owner's | **Owner call** (Q2) |
| 15 | macOS: 4 golden shards instead of 12 (GitHub Free allows 5 macOS jobs at once, so 14 macOS jobs run in 3 waves) | Same finding as plan 024 steps 2–3 (timed shards, fewer of them, waits not runs set the wall time) | Already planned (024) |
| 16 | Build the compiler once per OS, upload it, shards download it | Plan 024 step 1 | Already planned (024) |
| 17 | GitHub ruleset: only the owner may push, force-push or delete `main`, `dev`, `v*` | Repo setting, not code | **Owner call** (Q4) |
| 18 | Scheduled `prune-verify.yml` deletes `verify/*` branches merged into `dev` or older than 7 days | Agents never delete branches; a workflow the owner enables is the owner's deletion. Only matters with rec. 1 | Depends on Q1 |
| 19 | Record `Verified-CI: <run url>` in the `--no-ff` merge message into `dev` | No conflict | Adopt with rec. 1 |

## What is wrong in Neon's code

Reference only; none of it is applied.

- `ci-patch-full.yml.txt` builds with `scripts/ci/build-compiler.sh`, which does not exist. Our build step is
  `bash scripts/bootstrap-build.sh` (stage 0 from `bootstrap/bayan.c`, stage 1 from `src/`).
- It installs the .NET SDK. `ci.yml` has no dotnet; dotnet runs only in the weekly `ddc.yml` and the Visual Studio
  extension build.
- `slow` runs `scripts/test.sh --only slow`. The real arguments are `--skip golden --skip bayan --skip parity --skip runtime`.
- It sets `BAYAN_RESULT_CACHE: on` for the whole workflow, including `main` pushes: this breaks R13 (see rec. 12).
- `range-checks` and `windows-known-failures` are stubs; the bootstrap check, golden-commit and bootstrap-fresh
  checks are missing.
- `ci-trigger-patch-first.yml.txt` adds `push: dev` (we decided a push to `dev` starts no CI run; `dev` reaches CI by
  PR) and uses `actions/checkout`, which spec 015 replaced with a shell fetch.
- `prune-verify.yml.txt` uses `actions/checkout` too, and deletes refs with `git push origin :refs/heads/...`.
- `verify-push.sh.txt` is careful (refuses anything outside `refs/heads/verify/`, never forces, caps 2 runs in flight),
  but would live in `scripts/ci/` beside `open-dev-pr.sh`, and new scripts are meant to be Bayān or shell in
  `tools/<area>/` (decision 2026-11-28-012 §1).
- Cache scoping, which Neon got right: a push to `verify/*` can read only its own caches and those of the default
  branch, which is `main`. Caches written on `dev` or on another `verify/*` branch are invisible to it.

## Questions for the owner

| Q | Question | Options and cost |
|---|---|---|
| Q1 | May the agent push `verify/<topic>-<sha>` branches to get CI's Windows proof? | (a) yes, through a wrapper like `verify-push.sh`: about 80 min instead of 4.5 h, uses Actions minutes, adds `verify/**` to `ci.yml`; (b) no, wlt1 stays the Windows proof, started in parallel with wp1 (rec. 2) |
| Q2 | Push `dev` per feature or daily instead of in large batches? | Smaller CI failures to bisect; each PR still runs the full 43 jobs until plan 024 lands |
| Q3 | Where does Fil-C enforce: release preflight only, nightly + preflight, or also PRs touching the emitter/runtime? | Neon's pick: nightly + preflight, PRs only for codegen/runtime paths |
| Q4 | Add a GitHub ruleset so only the owner can push, force-push or delete `main`, `dev`, `v*`? | Owner's repo setting; independent of Q1 but makes Q1 safer |
| Q5 | Allow a shared CI result store (020 cache through `actions/cache`) for PR runs to `dev`? | Needs a spec 020 change to R21 (stores never copied); `main` and release stay off under R13 either way |

## Adopted without a decision (process habits, no rule changes)

- Start wp1 and wlt1 together.
- Review watermark right after a merge into `dev`, before the full runs.
- Remote runs write a progress file; the watchdog reads it before calling a run stuck.
- Fil-C and the memory gate run in parallel at release.
- Writer-loop runs on wp1/wlt1 may set `BAYAN_RESULT_CACHE=on`; gates named in R13 stay off.
