# 2026-12-25 0.5.9 memory fixes on `dev`

## What changed
- The use-after-free through `if let`, `switch` and similar is closed (spec §9.4 rule 5). **Breaking:** changing the viewed place before the name's last use is now an error (BYN3004/3005/3006).
- Both of Lawh's leaks are fixed. A moved `Sender` now ends its channel at the end of the statement.
- `bayan cc` refuses a `.byn` input. This replaces your 12-19 answer ("pass it to the C compiler").
- `dev` pushed: f10c35f8c1, bootstrap regenerated.

## Verified
- Landing on wp1: golden, leak shapes (over ratchet 0), script and Bayān test blocks, regeneration → LANDED; pre-push → PASS.
- Claude Sonnet review of the region rule: no accepted use-after-free, no panic.
- Not verified: the review did not try `try`/`catch`, property setters or `Owned` patterns. Full suite, Windows and mutation runs come at the freeze.

## Open
- The region rule also rejects safe code: a change in an `if` arm ends the name in the `else` arm.
- 0.5.8 accepts two spawns then `mutableSpan()`; `dev` rejects it.

## Next
- A lead worker fixes both, then the other regressions. Then consumers and docs, review, renumbering, full runs.

## Questions
The three in `2026-12-25-release-059-roadmap.md` are still open.

### Q4. `bayan cc` refuses `.byn` inputs. Keep it?
- [x] Keep (recommended): the error says what to use instead
- [ ] Pass them to the C compiler, as before

Meanwhile: kept.
Done: owner kept it (2026-12-25); already on `dev` (f10c35f8c1), Q1409 records it.
Note:
