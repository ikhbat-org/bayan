# Current

- **T33 — Release 0.5.9** (`work/tasklist.md`): plan in `docs/plans/2026-12-25-061-release-059-roadmap.md`.

## Handoff

2026-12-28 night. Owner's instruction: work unattended until done; fix CI, use-after-free, leaks and anything else found; coordinate with Neon; document everything; commit only through worker branches or `land-direct`; leave nothing uncommitted. `main`, tags and force pushes stay the owner's.

State: `dev` pushed at c04fb53600 with the consumer blockers fixed (dyn-call store summaries, postfix-`if` borrow order, temporary-view leak, `Time` help). Digest: `work/digest/2026-12-28-059-blockers-fixed.md`. Gates passed on 4f2dca4fea: leak shapes, Fil-C (copy `tmp/ci/filc-gate.sh` into the wp1 clone first). Running: full suite wp1 and wlt1, CI 52323959714.

Left before the cut: those three results; frozen re-export; check-time re-measure; the unverified Dalil `file-ops.byn:164` error and the `parentPath` borrow (false positive?); then `ship.sh gates` and `cut`.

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
