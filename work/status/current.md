# Current

- **T33 — Release 0.5.9** (`work/tasklist.md`): plan in `docs/plans/2026-12-25-061-release-059-roadmap.md`.

## Handoff

2026-12-28 night, for the next worker. **Owner: hold 0.5.9 until the lambda/arena use-after-free is closed; use Neon, "whatever you have to"** (answer in `work/digest/2026-12-28-059-blockers-fixed.md`). Unattended; fix what you find; `main`, tags, force pushes stay the owner's.

**1. The hole.** A lambda stores text it builds through a capture while the caller provides the arena. Source of the claim: `~/.pi/workers/jobs/lead-l6eh/result-1.md`, before its later rounds (Q1444, function values under an arena). On c04fb53600 it is **not reproduced**: value param, function-value call, nested lambda, lambda calling a function, method, block-scoped arena all give BYN3305 (`tmp/lambda-arena-probe.py`, run from `tmp/ci/e/lam/` with `tmp/bayan-time`; its local-fn-value and interface cases are mistyped). `docs/bayan-guarantees.md` lists no such hole.
Next: have Neon hunt for an accepted form (interface/`dyn`/generic dispatch, function values in fields and lists, `spawn`, returned or `ref` captures, lambdas across packages), ASan each. Found: fix with a `diag/` case. None: add the direct form as a `diag/` case, tell the owner it was already closed.

**2. Gates.** `dev` is c04fb53600 on origin, plus local docs commits (not pushed). Passed on 4f2dca4fea: leak shapes, Fil-C (needs `tmp/ci/filc-gate.sh` copied into the wp1 clone). Running when handed off, check the `result ... rc=` line: `tmp/hosts/wlt1-suite-4f2dca4fea.log`, `tmp/hosts/wp1-suite-c04fb53600.log`; CI run 52323959714 (`gh run view`). A dead local job can leave a remote run holding the clone's lock.

**3. Then.** Frozen re-export; check-time re-measure (was 7.9 s, seen 8.0-8.3); Lawh `examples/`, `demo/` on a copy; Dalil `file-ops.byn:164` and the `ops.parentPath` borrow (false positive?), `~/.pi/neon/state/reports/ask-202612281322-kzn7.md`; `ship.sh gates`, `cut`; stop before `main`.

Traps: Neon via `deno run -A tmp/neon-skip12.ts code|ask ...` (think2 signed out); `lead-gpt`/`reviewer-gpt` refuse memory-safety work; golden files in their own commit naming a sha or Q###; `land-direct` often hits a short-lived `.git/index.lock` (wait, run the printed commands); `src/` changes need `scripts/dev.sh regen-bootstrap`.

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
