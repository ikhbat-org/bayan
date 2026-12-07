# Unmerged worktree branches: merge plan (2026-12-08)
Release: unscheduled (0.5.0 for the compiler branches)
Status: open. Owner rule 12-08: at most 20 worktrees; work that cannot merge now gets a plan and merges soon.
Sources: triage `tmp/027/triage-unmerged.txt` (worker triage-unmerged-1208); conflict counts from
`git merge-tree --write-tree dev <branch>` at dev 1cad486155.

## Done today
- Merged into dev: `docs/ci-speedups`, `docs/session-2026-12-06` (plan 028), `feat/029-t15-wp1` (handoff),
  `docs/session-2026-12-07`, `docs/progress-2026-12-05-b`.
- `feat/029-t11` (029 T11–T13 + the L040 fix cb6ba297a9, never on dev before): dev merged in (cdecedc630), bootstrap
  regen + full suite on wp1, then merge into dev.
- Superseded/scratch branches pinned for removal: `scripts/cleanup/superseded-unmerged-2026-12-08.pins`.

## Order
| # | Branch (with workers it holds) | Left to do | Conflicts vs dev | Effort |
|---|---|---|---|---|
| 1 | `chore/worker-rv029-fix` | 4 patches not in `feat/029-t11`: compare with the merged 029 on dev; cherry-pick what is missing or drop | 2 files | 0.5 h |
| 2 | `feat/ci-timed-shards` (+ `chore/worker-ci-timed-shards`, `feat/ci-compiler-once`) | Q1322 baseline CPU is on dev, so the SIGILL cause is gone: merge dev in, regen, push the work branch, rerun CI for the step 1/2 timings; cherry-pick doc 31f6f1aed4 from `ci-compiler-once` | 4 files | 2–3 h |
| 3 | `feat/020-followups` (+ `chore/worker-rv-020-scratch`, `chore/worker-byn020-shell`, `chore/worker-w020-lows`) | Run T13b's Bayān side on wp1; fix item 1 of 020's docs check; fold the review and LOW fixes; merge dev in | 4 files | 2.5 h |
| 4 | `feat/if-let-narrowing` (+ `chore/worker-iflet-w1/-w2`, `chore/worker-hover-narrow`, `chore/worker-take-defer/-dynref/-order/-payload`) | Neon's HIGH findings on `take()` F1–F4, gate, LSP session record, merge dev in (63 patches); unblocks plan 028 T0 | 8 files | 4–6 h (ccc session) |
| 5 | `feat/027-p2-plan-ccc` | 027 phase 2 plan (T142) after T141, owner review; lands with `feat/027-effects` | n/a (027 line) | 3–4 h session |

After each merge, the branch and every worker branch it holds go into the next cleanup run the same day.
