# Current

- **T33 — Release 0.5.9** (`work/tasklist.md`): plan in `docs/plans/2026-12-25-061-release-059-roadmap.md`.

## Handoff

2026-12-28 (wrap-up: Claude 7-day limit at 2%, resets Thu 18:00). Owner's instruction: work unattended until done; fix CI, use-after-free, leaks and anything else found; coordinate with Neon; document everything; commit only through worker branches or `land-direct`; leave nothing uncommitted. `main`, tags and force pushes stay the owner's.

State: queue items 1-4 done; item 5 in progress. No workers or jobs running. `origin/dev` is b8f7dfff6e (both CI fixes pushed, editor-gate green); later local commits are docs only and unpushed (`git push origin dev`).

CI run 52197760712 (f3f22fb275), all read:

- `site`: fixed (b8f7dfff6e).
- osx-arm64 jobs "cancelled": GitHub did not give them a runner (hosted capacity). Not a code failure; rerun.
- `windows-known-failures`: one new failure, `run/spawned-error-arena-valid`, golden 6/12 on win-x64 (case from eb694f8799). **Next: find why** (log in the run's `test-logs-win-x64-6` artifact names only the case; run it on wp1 Windows), fix, then `gh workflow run ci.yml --ref dev`.
- Everything else passed, including all Linux and the other Windows jobs.

Then items 6-7. Cut blockers: `docs/bayan-roadmap.md` date is older than v0.5.8; `0.5.9-dev` strings remain under `docs/`. Re-measure compiler check time after the region changes (7.9 s before, 8.0-8.3 s seen).

Limits: Claude weekly about 3%: no Claude workers unless asked. `lead-gpt` and `reviewer-gpt` refuse memory-safety work; use Neon (`deno run -A tmp/neon-skip12.ts code|ask ...`, forces think3; think2 is signed out). `land-direct` often fails to return to `dev` on a short-lived `.git/index.lock`: wait, then run the steps it prints. `bayan-test01` did not resolve from mb1. Owner questions: `work/digest/2026-12-27-059-status-and-decisions.md`, Q1445. Follow-ups from review: thin error-payload test coverage (generics, `ref`, packages); unverified escape claims in `~/.pi/neon/state/reports/ask-202612272151-79wo.md`.

### Queue (in order)

1. Renumbering + use-after-free fixes: `lead-335e` (contains `lead-gpt-ze99`). Merges `dev`, handles Neon findings (`~/.pi/neon/state/reports/ask-202612261600-vl5l.md`), regenerates, golden on wp1. Then review, land.
2. New use-after-free (store through by-value `Span` or narrowed `ref List?`): after item 1, same files. Fixed in 0.5.9 (plan 061: a use-after-free blocks it), with cases.
3. Small generated shape matrix under ASan (plan 062, item 0.2), then a Neon review of the whole release diff.
4. Land docs: `lead-n04q` (plan 062), `lead-csre` (CI audit) after re-review, `builder-7vgc` (release docs, after item 1).
5. Full CI on `dev`, fix every red job; LSan, Fil-C, frozen re-export before the cut.
6. CI fixes from the audit (scheduled CI on `dev`, false alarms, nightlies, shard balance, macOS subset), on their own branches; do not change release gates before 0.5.9 is cut.
7. Lawh, Midad, Dalil built on copies; tell Lawh and Midad the new codes on the board; full runs on wp1 and wlt1; leave `dev` ready for the owner to merge and tag.
8. After 0.5.9: Harf's B4 (Q1403, Q1406), then B6; B1, B2, B3, B5 next (`work/todo.md`, "Harf asks"); plan 062 and the rest of the leak work.

### Notes

- A killed local `git push` leaves its pre-push run going on wp1 (`/home/sy/code/warm.lock`).
- Owner decisions: plan 062 "Owner decides"; `work/digest/2026-12-25-release-059-roadmap.md`.
