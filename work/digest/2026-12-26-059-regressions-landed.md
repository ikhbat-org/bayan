# 2026-12-26 0.5.9 false rejections and task views on `dev`

## What changed
- The false BYN3004 after two reading spawns is fixed; a change in one `if`/`switch` arm no longer ends a name used only in a sibling arm.
- Several use-after-free holes closed, also open in 0.5.8: a task holding a span or slice while its owner is replaced or cleared, loops around `spawn`, `defer` in a `scope`. **Breaking:** these are now BYN3004.
- `dev` pushed: a09d31c50a, bootstrap regenerated.

## Verified
- Landing on wp1 → LANDED, leak shapes 0 bytes; pre-push → PASS.
- Full golden `run/ diag/ sem/` → 8864 passed, 0 failed (one commit before the last test and doc fixes).
- Claude Sonnet re-review: no memory hole or panic found.
- Consumers on copies: Lawh `check` passes; Midad 5 errors, Dalil 6, all intended breaks. Their tests did not run.

## Open
- **My mistake on wp1:** a cleanup command lost a variable and ran `rm -rf /tmp/*` as your user `sy`, instead of clearing test scratch. Root-owned files were untouched and no CI job had run since September. Any files of yours in wp1's `/tmp` are gone.
- While a task holds `h.xs.span`, changing `h.ys` is wrongly rejected.
- `h.xs[0] = 4` while a task reads `h.xs` is accepted: a data race, also in 0.5.8.
- Leaks: built strings in a list given to tasks (Q1438); `spawn rl([[1]])`, 32 bytes.

## Next
- A lead worker takes the three open code items; a builder takes the tidy phase. Then release docs, review, renumbering, full runs.

## Questions
The three in `2026-12-25-release-059-roadmap.md` are still open.
