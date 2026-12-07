# Plan 029: self-hosted runners on wp1 (WSL) and wlt1 for golden shards

Status: draft, for owner approval. Nothing is installed until the owner approves this plan. Tier: Standard.
Release: unscheduled
Sources: owner, 2026-12-05 ("measurable development speed", answer "Write a plan for it"); plan 024 step 0 (GitHub Free: 20 concurrent hosted jobs, 5 macOS); dev run 47511343569 (157 min) and 0.4.3 run 46967738908 (156 min, slowest job 43 min).

## Why
Queue wait, not run time, sets CI wall time: a 41–44-job run queues behind 20 hosted slots. Self-hosted jobs do not count against the hosted concurrency limit, so moving Linux and Windows golden shards to wp1 and wlt1 frees hosted slots for macOS, `other` and `slow`. Plan 024 steps 1–3 cut the job count; this plan cuts the queue for what is left. Measure after 024 step 3 lands, so the two gains are not mixed.

## Security (the deciding constraint)
The repository is public. A self-hosted runner executes whatever a workflow runs, on a machine that also holds the owner's work trees and credentials. Rules:
- **Never on pull requests from forks.** Every self-hosted job carries `if: github.event_name != 'pull_request' || github.event.pull_request.head.repo.full_name == github.repository`. The dev batch PR comes from a branch in this repository, so it still runs there; a fork PR gets hosted runners only.
- **Triggers:** `push` to `main`, `workflow_dispatch`, and same-repository `pull_request`. No `pull_request_target`, no `issue_comment`, no `workflow_run` on self-hosted jobs.
- **Org setting** (check, then set): fork pull request workflows require approval for all outside contributors.
- **Runner group:** if the plan tier allows a custom runner group limited to this repository and to `ci.yml`, use it; on GitHub Free only the default group may exist (check before install; if so, the job-level `if:` above is the only guard and the runner is registered at repository level, not organization level).
- **Isolation:** a dedicated local user per host (`gh-runner`), no access to `C:\home\code` work trees, no `gh` token, no ssh keys, no owner credentials. The runner's work directory on its own path. WSL: a separate Debian distro instance (`Debian-runner`) so the owner's WSL home is not visible.
- **Ephemeral:** `config --ephemeral`, one job per registration, re-registered by a host-side loop, so no job sees the previous job's files.
- **Secrets:** `ci.yml` golden shards use none; the runner jobs get `permissions: contents: read` only.

## Labels and placement
| Host | Runner | Labels | Jobs |
|---|---|---|---|
| wp1 | Debian-runner (WSL) | `self-hosted, linux, x64, bayan-wp1` | `golden-linux-x64` shards |
| wlt1 | Windows | `self-hosted, windows, x64, bayan-wlt1` | `golden-win-x64` shards |
| hosted | — | `ubuntu-latest`, `windows-latest`, `macos-latest` | `compiler-*`, `other`, `slow`, macOS shards, joins, known-failures |

- One runner per host at first (each shard already runs `--jobs` wide). wp1's WSL cap is 15 GB with at most 16 workers; the runner's `--jobs` is set to fit that, measured on the first runs.
- `compiler-<rid>` stays hosted: the shards download its artifact as today, so the binary under test is built the same way on both runner kinds.

## Fallback to hosted
GitHub does not reroute a job whose self-hosted label has no online runner; it waits. So the choice is explicit:
- A repository variable `BAYAN_RUNNERS` (`hosted` | `self`). Each golden job computes `runs-on` from it, default `hosted` when unset. The owner flips it; one dispatched run proves each state.
- A job-level `timeout-minutes` stays at R17's 45 min plus setup; a host that is off shows as a queued job, and the fix is flipping the variable, not editing `ci.yml`.
- Host maintenance (disk floor 30 GB, zig cache growth, Defender exclusions on wlt1) goes into the existing cleanup scripts and a pre-job disk check that fails fast under the floor.

## Steps (after approval)
1. Checks (GitHub docs, recorded with links): self-hosted jobs fall outside the hosted concurrency limit, and a job with no online runner for its labels waits rather than rerouting (the two premises above); plan tier's runner-group options; the fork-approval setting; disk and memory headroom on both hosts. Output: a short table in this plan.
2. wlt1: create the runner user, install the runner as a service in ephemeral mode, label `bayan-wlt1`. Dispatch one run with `BAYAN_RUNNERS=self` on a work branch; compare Windows shard times with hosted.
3. wp1: same in the `Debian-runner` WSL distro, kept running while the runner service is registered.
4. `ci.yml`: the `if:` guard, `runs-on` from `BAYAN_RUNNERS`, `permissions: contents: read`, disk pre-check. Script test that every job whose `runs-on` can resolve to `self-hosted` carries the fork guard.
5. Measure: wall time, queue wait and runner time against the plan 024 step 3 run; record in *Results*.

## Risks
- **Public-repo code execution** on the owner's machines: the fork guard, a dedicated user and ephemeral registration limit it; it is not zero, which is why this needs the owner's approval.
- **Host availability** (sleep, reboot, WSL shutdown, owner's own full runs on wp1): the variable switch and timeouts; owner full-suite runs and CI runs on the same host compete for CPU.
- **Result drift** between hosted and self-hosted images (zig, libc): shards use the downloaded compiler and the repo's pinned zig; the first runs compare result sets with hosted.
- **Existing runner on wp1:** the owner's `Debian` WSL distro already runs an Actions runner service (`/home/sy/actions-runner`, agent `jaunty-wsl-debian`, registered to another repository; seen 2026-12-05). Bayān's runner stays out of that distro (`Debian-runner`), and both compete for wp1's CPU when jobs overlap.

## Questions (owner)
- Approve installing runners on wp1 and wlt1 under the rules above?
- Is a dedicated runner user on each host acceptable, or should the hosts stay unchanged until a separate machine exists?

## Results
(Filled in per step.)
