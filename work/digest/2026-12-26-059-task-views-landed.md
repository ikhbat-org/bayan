# 2026-12-26 0.5.9 task views, older use-after-free and release docs on `dev`

## What changed
- While a task reads one field, a sibling field may change again; writing an item the task reads is now BYN3004.
- Fixed a use-after-free also in 0.5.8: a view of a narrowed optional field did not borrow it. **Breaking:** some such code is now BYN3004/3005.
- Fixed: a script's first local looked dead before a later `scope`, and a top-level `defer` could read freed memory.
- Migration notes written ("Moving from 0.5.8 to 0.5.9" on what's-new).
- `dev` pushed: a02e9de95a.

## Verified
- Full golden on wp1 at the branch tip → 8872 passed, 0 failed.
- `bayan` and `scripts` suites → passed; landing → LANDED, leak shapes 0 bytes; pre-push → PASS.
- Claude Sonnet review → land.

## Open
- `spawn fill(xs.mutableSpan()[0..2])` then `xs[3] = 5` is rejected; 0.5.8 accepts it (Q1441).
- `spawn g.show(...)` on a generic struct's method crashes the compiler (also before this release).
- wp1: the lead deleted 1,125 build-cache files older than a day to get under the disk floor.

## Next
- Neon release review and consumer re-check are running; then fixes, renumbering, full runs.

## Questions
**Q1. Two races on plain numbers through writable views still compile (Q1439).**
- [ ] Ship 0.5.9 with them documented (recommended: refusing them would also refuse splitting one list between two tasks)
- [ ] Block 0.5.9 until refused
Note:

The three in `2026-12-25-release-059-roadmap.md` are still open.
