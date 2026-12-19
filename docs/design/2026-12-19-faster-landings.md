# Faster and sturdier landings

Status: implemented in `scripts/agents/land-queue.sh`, `land-branch.sh` and `land-transient.sh`; tests in `scripts/agents/land-queue.test.sh`
Snapshot: 2026-12-19; not maintained. Current behavior: the header comments of those scripts and `docs/bayan-contributing.md` "Landing worker branches".

## The problem

A landing was serial: merge dev into the worker branch, then on one host full golden (`run/ diag/ emit/ emit-c/`, about
25–30 min), leak shapes (about 5–10 min), bootstrap regen (about 5 min), golden-commit-check, merge into dev, push: 45–50 min
an entry, so four queued entries took over three hours. A held `.git/index.lock`, a dropped ssh connection or a host short
of memory failed the entry, and someone had to `retry` it.

## What changed

| # | Change | Where | Saves |
|---|--------|-------|-------|
| 1 | Transient failures retry: a git merge or push stopped by `index.lock` / a ref lock / the network, a run.sh with no result line (ssh 255, `Could not resolve host`, `Connection reset`, ...) up to `LANDQ_TX_TRIES` (3) more times, `LANDQ_TX_WAIT` s (20) apart; a memory env-check refusal waits `LANDQ_MEM_TRIES` (6) × `LANDQ_ENV_WAIT` (300 s). The disk floor keeps its prune-then-retry. A transport failure past the tries is `HOST UNREACHABLE <host>`. | `land-transient.sh`, `land-branch.sh` `onhost`, `merge_ref`, the merge into dev; `land-queue.sh` `push_dev` | a whole re-landing (45 min) per flake |
| 2 | Scope: when the branch's diff against dev touches only `docs/`, `changelog.d/`, `site/`, `.github/`, `scripts/` or `*.md` (nothing under `src/`, `runtime/`, `lib/`, `std/`, `bootstrap/`, `tests/`; any other top-level path counts as code), golden, leak shapes and regen are skipped; `test.sh --only docs` and `--only scripts` run instead. The log says why (`scope: ...`). `LANDQ_SCOPE=full` forces the full landing. | `land-branch.sh` `scope_of` | ~35–40 min of such an entry |
| 3 | Overlap: leak shapes (or the docs check) run on a side host (the first of `LANDQ_SIDE_HOSTS`, `wp1 bayan-test01`, that is not the golden host; bayan-test01 with 2 jobs; clone `land-side`) while golden runs. The side does not wait: if it cannot run the step (env-check, unreachable) the step runs on the golden host afterwards; if it failed and golden then committed expected files, it reruns there on the new commit. | `land-branch.sh` `side_start`, `side_wait` | the leak-shape time, ~5–10 min an entry |
| 4 | Merge train (`LANDQ_TRAIN=1`, default): with 2 or more pending entries the runner lands up to `LANDQ_TRAIN_MAX` (4) at once. Branch `land/train` (worktree `tmp/land-train` of the main checkout) starts at dev; each `worker/<id>` is merged `--no-ff` with its own message in queue order; one golden, leak shapes, regen; the expected-file commit names every cause; dev fast-forwards to the train and one push follows. If the train fails, its entries land one by one (no bisection). | `land-queue.sh` `q_train`, `land-branch.sh --train` | (n−1) test runs for n entries |

## Expected time per entry

- One code entry alone: 45–50 min → about 38–42 min (leak shapes overlapped).
- A docs/scripts-only entry: 45–50 min → about 10 min (stage-1 build plus the docs and scripts parts).
- Four code entries queued: 3+ hours → one train of about 40–45 min (12 min an entry), or, when the train fails, the
  train's golden time plus four single landings (no worse than before by more than one golden run).
- Flakes cost a retry of seconds to minutes instead of a failed entry and a manual `retry`.

## Decisions

- Train shape: dev fast-forwards to `land/train`, so the expected-file and regen commits of a train sit on dev's first-parent
  line after the merges (a single landing keeps them inside the branch). Each branch still has its own `--no-ff` merge with
  its message; `results.tsv` records each entry's merge commit.
- A runtime-version conflict between two branches of a train fails the train (resolve-rtver.sh reads ours as the branch); the
  one-by-one landing then renumbers as before.
- The scope rule counts `scripts/` as docs-like, as asked; a change to `scripts/hosts/` or `scripts/test.sh` that alters how
  golden runs is not caught by the script tests alone. `LANDQ_SCOPE=full` is the override.
- Side-host choice is static (the list order), not a load probe; a busy side host falls back through the env-check.

## Left

- Bisecting a failed train (now: one by one).
- Choosing the side host by load (free memory, running clones) instead of list order.
- Splitting golden itself across two hosts (fan-suite style) for single entries.
