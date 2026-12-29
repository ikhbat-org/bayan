# Handoff: landing 0.5.9 and acting on the open-questions brief (2026-12-25)

Status: open; paused at the usage limit
Release: 0.5.9
Sources: `docs/handoffs/2026-12-24-fix-059-finish.md`, `docs/design/2026-12-24-open-questions-brief.md`, wp1 suite run on 15dc255fbf, two Neon reviews

## Owner's ask (2026-12-24)

Finish the 2026-12-24 handoff (regen, suite, merge and push, renumbering last before the freeze). Opus worker for hard coding; Neon to specify, design, verify and review. Send the brief to Neon, act on what both agree, keep the rest for the owner. Write a document showing the language changes, each with before and after code from real programs. The owner may reverse anything.

## Done

- Bootstrap regenerated on wp1 (15dc255fbf); `strncmp` replaced for the libc inventory (272c4b1b86). The four `scripts/ci` checks pass.
- Full suite on wp1 at 15dc255fbf: golden 43,222 passed and 21 failed; `bayan`, `parity` and `scripts` also failed; `repo`, `runtime` and `docs` pass. Logs: `.worktrees/finish/tmp/hosts/suite/`.
- Neon review of all rows. Both agree with the brief on all 59, with these changes:
  - Q1273 and Q1084, listed as still to build, are already built.
  - Q1390: create-only-if-absent already landed; only append is missing. Q1392: bulk reading landed; only the macOS hidden flag is missing.
  - Do not close Q1380, the first Q1396, Q1420, Q1407, Q1289, Q1316 or Q1399. Q1423–Q1428 and Q1433–Q1435 also lack headings.
  - Design for rows 1–17: main checkout, `tmp/neon-design-1-17.txt`.

## In progress (may still be running)

In `.worktrees/lang`, branch `feat/059-language-answers` (from 15dc255fbf; workers merge into it):

- `lead-1x02` (Opus): finished and merged into `feat/059-language-answers` (503b438b42): Q1320 (new BYN3008), Q1387. To check in review: Q1436, two use-after-free cases still open (through the view itself, ASan-confirmed; a `this` method assigning a borrowed item, not reproduced); fuzz self-test `channel of tasks…` fails on BYN6017, as the old compiler does; `run/ffi-callback-reserve-in-call` mismatch not rechecked; new BYN3008 in five `narrowing-*dyn-ref*` cases. Report: `/Users/sy/.pi/workers/jobs/lead-1x02/result-1.md`.
- `builder-u0e9`: stopped early, not merged; branch `worker/builder-u0e9`. Q1314 is committed (BYN1094, bootstrap not regenerated). Q1332 is uncommitted in its worktree at `tmp/q1332.patch` and needs a new frozen input file, because `u8(300.0)` in one is referenced by 119 golden cases (rewriting it on wp1 is the normal golden procedure). Q1315, Q60, Q1391, Q1330, Q1392 and the spec sentences are not started. It also found a BYN4001 bug: a value-returning `catch` fallback inside an interpolation in `void main()`.

## Next steps

1. Triage the 21 golden failures and the `bayan`, `parity`, `scripts` failures. Most golden ones are lambda and closure escape `diag/` cases: compare with the handoff of 2026-12-24 (rewritten expected files).
2. Merge `fix/059-finish` into `dev` with `--no-ff` and push, once green.
3. Review the two worker branches with Neon, run the suite on wp1, merge, push.
4. Write the decision record for the agreed rows (flag that Q1387 (b) changes the owner's choice of 2026-12-15), queue the agreed "Later" builds in `work/todo.md`, close entries.
5. Write the before/after document for the owner (`docs/design/`). Real examples are in Midad (`src/buffer/file.byn:36`, `source.byn:210`), Lawh and Dalil under `~/Developer/extrode.com/` (read only).
6. Renumbering (T8) last: `bash tmp/kept-038/t8.sh`. New codes from step 3 need map rows. Tell Lawh and Midad first.

## Open for the owner

Nothing disagreed so far. Rows marked "Later" or "App" are agreed but will only be recorded and queued, not built.
