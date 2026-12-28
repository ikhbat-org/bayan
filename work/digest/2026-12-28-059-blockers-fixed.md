# 2026-12-28 0.5.9: consumer blockers fixed, on `dev`

## What changed
- Pushed `dev` at c04fb53600. Fixed: the flood of false store errors through `dyn ref` and interface calls (copies of Midad: 487 errors → 8, Dalil: 231 → 14, before the next fix), a false BYN3323 on postfix `if` (a regression since 0.5.8), a temporary-view leak, and a wrong `Time` → `time` help.
- Upgrade rewrites are in `changelog.d/summary.md` and on the coordination board.

## Verified
- Golden on wp1 (e4ceca2ecc): 43399 passed, 0 failed, 56 pending.
- wp1 on 4f2dca4fea: leak shapes 46/0, no leaked bytes; Fil-C gate rc 0.
- Not verified yet: full suite on wp1 and wlt1 and CI run 52323959714 (running); frozen re-export; check-time re-measure; Lawh examples and demos.

## Open
- One Dalil error is a real use-after-free in Dalil (`bytesPath`); Dalil confirmed it and is fixing it.
- Still accepted use-after-free: a lambda stores text it builds through a captured variable while the caller uses an arena (also in 0.5.8).
- Some safe consumer code is now refused and needs small rewrites.

## Next
- Finish the gates, then `ship.sh gates` and `cut`; stop before the merge to `main`.

## Questions

### Q1. May 0.5.9 ship with the lambda/arena hole documented?
- [ ] Yes (recommended): narrow, also in 0.5.8
- [x] No, hold until it is closed

Meanwhile: I prepare the cut; `main` and the tag stay yours. (Same question as Q3 in the 2026-12-27 digest.)
Note: Use Neon workers whatever you have to to close it. In fact, I think you should to a handoff for continuing and I'll restart with another worker.
