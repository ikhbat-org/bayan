# 2026-12-27 0.5.9: status and decisions

## What changed
- On `dev`: leak fixes, diagnostic renumbering with the by-value view use-after-free fix (`e6b6a75946`), lower build memory (`c06582783d`), CI false-alarm fixes, the generated ASan shape matrix (`fe38773824`), plan 062 and the CI audit.
- Not yet on `dev`: more use-after-free holes closed, checker about 3 times faster (`lead-l6eh`, review passed, full run pending); narrowed-store leaks (`lead-n3s5`); four findings of Neon's release review (`lead-jwpe`); release docs (`builder-7vgc`).

## Verified
- CI run 52075696796: every job that ran passed; four macOS shards were never picked up by a runner and are rerunning.
- Not verified: Lawh, Midad, Dalil against the new compiler; the final LSan, Fil-C, frozen re-export and wlt1 runs.

## Open
- Still a use-after-free after `lead-l6eh`: a lambda stores text it builds through a captured variable while the caller uses an arena allocator (documented).
- Some correct programs are now refused (BYN3327 `dyn ref`, BYN3305 function values under an arena), documented with workarounds.
- String leaks (Q1400, Q1443) stay for 0.6. Windows has no `.compute` workers (goes in the release notes).
- `bench-nightly` and `result-cache-nightly` (issue #19) stay red.

## Next
- Land the three branches and release docs, final runs, leave `dev` for you to merge and tag. Then Harf's B4, B6, then plan 062.

## Questions

### Q1. Plan 062 direction (`docs/plans/2026-12-27-062-memory-safety-plan.md`)
- [ ] D (recommended)
- [ ] B only
- [ ] The study's C

Meanwhile: only stage 0 is worked on, which all three need.
Note:

### Q2. While stages run, accept that some safe programs are refused until stage 4, each with a workaround in its help text?
- [ ] Yes (recommended)
- [ ] No

Meanwhile: yes.
Note:

### Q3. Does an accepted unsafe program always block a release, with exceptions only by you, by name?
- [ ] Yes (recommended)
- [ ] No

Meanwhile: yes. The one known lambda/arena hole above is such a case: tick here or say so in the note if 0.5.9 may ship with it.
- [ ] Ship 0.5.9 with that hole documented (recommended: it is narrow, and also in 0.5.8)
- [ ] Hold 0.5.9 until it is closed

Note:

### Q4. Data race rule (Q1439, fix in 0.6): refuse sharing when?
- [ ] Only when a task may run on another thread (recommended)
- [ ] For every task

Meanwhile: nothing built.
Note:

### Q5. Plan 062, items 6 to 8 (pick any)
- [ ] Set the compile-time and memory budget from stage 3's first measurement (recommended)
- [ ] After stage 3, do `Text` or stage 4 first by whichever unblocks Lawh and Midad (recommended)
- [ ] A small formal model of the rules at stage 4, not a release gate (recommended)

Meanwhile: nothing depends on it before 0.6.
Note:

### Q6. Should `provide` inside `unsafe because` skip the arena-store check (Q1445)?
- [ ] No, only the compiler's own package is exempt (recommended: what is in force)
- [ ] Yes, for every program

Note:

### Q7. `bench-nightly` is red: compiler build `alloc_bytes` is about 8% over its 5% limit; `alloc_calls` and `text_bytes` are 76% over an old baseline.
- [ ] Reset the baseline after 0.5.9 and file the growth for 0.6 (recommended)
- [ ] Find and undo the growth before 0.5.9
- [ ] Leave it red

Meanwhile: left red; no bound or baseline changed.
Note:
