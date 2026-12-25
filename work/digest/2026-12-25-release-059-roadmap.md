# 2026-12-25 Roadmap to 0.5.9

## What changed
- Plan in `docs/plans/2026-12-25-061-release-059-roadmap.md`, reviewed by Neon: tidy, memory bugs, consumers and docs, freeze (renumbering, then the final full runs), release.
- On local `dev` (2d430e50d9): the plan and the context-trim commits left on `integrate/059-worker-handoff`.
- The new 0.5.9 breaking changes are posted on the coordination board.

## Verified
- Neon's claims checked in part: particles P3 is built (its finding was wrong); release gates it listed were added.
- Not verified: which T31 items are already built.

## Open
- Use-after-free through `if let` over a field; two leaks Lawh reported today; `switch` leaks.
- Local `dev` is not pushed yet (goes with the next code landing).

## Next
- Two Opus workers fix the use-after-free and Lawh's leaks; a runner checks Lawh, Midad and Dalil against the new compiler. Then `switch` leaks, regressions, review, renumbering.

## Questions

### Q1. Move these out of 0.5.9? (pick any)
- [ ] `bayan cc` bundled toolchain and dropping zig (phases C, D) and `.byn` inputs → 0.6 (recommended)
- [ ] Program fuzzer, `bootstrap/bayan.c` split, `with: ref c` cleanup → 0.6 (recommended)
- [ ] Unbuilt rows of decision 036 → 0.6 (recommended)
- [ ] The rest of the LLM-oracle handoff (T31) → 0.6 (recommended)

Meanwhile: treated as moved; no work on them.
Note:

### Q2. Row 2 of decision 036 (`if let` stays, plus `not null let x`) changes your 2026-12-15 choice. Keep it?
- [ ] Keep (recommended): both reviews agreed
- [ ] Reverse it

Meanwhile: kept.
Note:

### Q3. Update the `repair-006` eval starter for untrusted stdin?
- [ ] Yes, add the approval row and make the one-line edit (recommended): the starter should not have a second error
- [ ] Leave it

Meanwhile: unchanged.
Note:
