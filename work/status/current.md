# Current

- **T33 — Release 0.5.9** (`work/tasklist.md`): plan in `docs/plans/2026-12-25-061-release-059-roadmap.md`.

## Handoff

2026-12-28. Owner's instruction: work unattended until done; fix CI, use-after-free, leaks and anything else found; coordinate with Neon; document everything; commit only through worker branches or `land-direct`; leave nothing uncommitted. `main`, tags and force pushes stay the owner's.

State: queue items 1-4 done. `dev` holds the error-payload, function-value, spawned-error, partial-`catch` and leak fixes and the 0.5.9 release pages; LSan (0 over ratchet) and leak shapes (0 bytes) passed on wp1 at 6ba68aca2d. Next: full CI on `dev` (item 5), then items 6-7. Cut blockers: `docs/bayan-roadmap.md` date is older than v0.5.8; `0.5.9-dev` strings remain under `docs/`. Claude weekly limit about 3%. Owner questions: `work/digest/2026-12-27-059-status-and-decisions.md`, Q1445.
Neon: `neon-think2` is signed out; `tmp/neon-skip12.ts` forces think3. `bayan-test01` did not resolve from mb1.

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
