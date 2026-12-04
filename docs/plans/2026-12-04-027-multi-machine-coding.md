# Plan: code on more than one machine (ccc, wp1, wlt1)

Owner request, 2026-12-04: use wp1, wlt1 and Claude Code cloud (ccc) to write code in parallel with the Mac, one
machine at a time, starting with ccc.

## Machines (measured 2026-12-04)

| Host | CPU | RAM | Free disk | Claude Code | Toolchain | Reach from the Mac |
|---|---|---|---|---|---|---|
| Mac (main session) | 10 cores | 64 GB | — | yes | zig, cc | — (load 9–12 with writers) |
| wp1 | Ryzen 7 7840HS, 16 threads | 62 GB (WSL capped at 15 GB) | 334 GB (WSL 90 GB) | Windows `claude.exe` | zig, gh, git, node | ssh, LAN |
| wlt1 | Ryzen 9 5900HX, 16 threads | 31 GB | 297 GB | Windows `claude.exe` | git, node (no zig, no gh) | ssh, LAN |
| ccc | 4 vCPU (approx.) | 16 GB | 30 GB | the session itself | gcc, clang preinstalled; Ubuntu 24.04 | GitHub only |

ccc facts (code.claude.com docs `cloud-environments`, `claude-code-on-the-web`, `cross-session-messaging`): the VM is
fresh per session, pauses when idle and can be reclaimed (conversation kept, shell state lost); commands over 10 min
move to the background; no inbound access, outbound SSH undocumented; GitHub goes through a proxy that allows pushes to
any branch name but no branch deletion, and `gh pr` returns 403; usage counts against the same subscription limits.

## What runs where

- **ccc:** small-footprint tasks: semantics or docs work whose tests are a few `diag/`/`run/` selectors and test
  blocks. Never `sem/` or the full suite (4 vCPU; `sem/` is 25 min on the Mac). Sessions are cheap to restart, so one
  task chain per session.
- **wp1, wlt1:** they stay the test hosts (full suite, Windows goldens, mutation). Coding on them is phase 2: the hook
  that refuses `claude` spawned from Bash on the Mac also covers `ssh wp1 claude`, so the owner starts those sessions
  (Remote Control or a terminal on the host), exactly like ccc.
- **Mac:** orchestration, gates, landing, writers for work that conflicts with what the others hold.

Work is split by file ownership, so parallel branches merge without conflicts: each handoff names the files the
remote session may touch and the files another writer holds.

## Sync and messages

| Direction | ccc | wp1 / wlt1 (phase 2) |
|---|---|---|
| Mac → remote, start | push `feat/<task>-ccc` with `docs/handoffs/<date>-ccc-<task>.md`; owner starts a ccc session on that branch with the one-line prompt | push to the host's clone over ssh (`git push wp1:<clone> <branch>`); owner starts `claude` there |
| Mac → remote, follow-up | `SendMessage` to the cloud session (listed by `ListAgents` as `cloud`) | `SendMessage` if the session has Remote Control on; otherwise a commit to the handoff file |
| remote → Mac | commits + pushes to its own branch; the handoff's *Status* / *Questions* sections; `DONE <sha>` marks the end | same, pushed to the Mac's repo over ssh or to GitHub |
| Mac watches | the watchdog cron runs `git fetch origin <branch>` and reads *Status* | `git fetch wp1` |

A cloud session cannot message back; git is the only return channel. The handoff tells it to push within 15 minutes
and after each task, so a stall is visible from the Mac.

## Landing a remote branch

1. `git fetch`, read *Status* and *Questions*.
2. Review against the handoff's task lines (the `review` worker class with the handoff as criteria; findings go back
   by `SendMessage` while the session lives, else to a Mac writer).
3. `sem/` and the touched parts on wp1 (`scripts/selfhost/wp1-test.sh <branch> golden`), split commits checked.
4. `git merge --no-ff` into the spec branch; the remote branch stays (no deletion).

## Phases

1. **ccc pilot (now):** 027 T43–T46 (`defer canceling` in the binder) on `feat/027-t43-ccc`. Measures ccc speed (the
   handoff's *Machine* section: build and `diag/` timings) and the protocol.
2. **After the pilot lands:** keep one ccc session per independent 027 stream (next: T41/T42, `express.byn` sink and
   effects; then runtime T70 once T65 is near). Decide from the pilot's timings whether two ccc sessions at once pay.
3. **wp1 coder:** the owner starts `claude` on wp1 in a clone (`C:\home\code\bayan-cc`), same handoff format, sync
   over ssh; it runs its own `sem/` (16 threads).
4. **wlt1 coder:** as wp1 once zig is installed there (the owner's call: `winget install zig.zig`).

## Risks

- Subscription limits are shared by every session: each added coder burns the same weekly budget faster. Keep remote
  sessions to tasks with a written handoff, no exploratory work.
- ccc reclaim loses shell state mid-task; the push-after-each-task rule bounds the loss to one task.
- Conflicts on shared files (`codes.byn`, `027-tasks.md`, the progress log, `FREEZE.tsv`): append-only edits; the
  Mac resolves at landing.
