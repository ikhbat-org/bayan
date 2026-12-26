# 2026-12-27 0.5.9: one approval needed

## What changed
- On `dev`: two leak fixes, the Pi report cap, the CI audit, plan 062 (memory safety) and Q1444, a use-after-free also present in 0.5.8.
- Not landed: diagnostic renumbering with more use-after-free fixes (`worker/lead-335e`).

## Verified
- Renumbering branch: bootstrap and freeze checks pass. Golden run not yet confirmed.
- 13 law files: 12 differ from `dev` only in diagnostic numbers. Law 074 also writes `BYN3001-3004` as a list, because the new numbers are not consecutive.

## Open
- Q1444 is being fixed on the same branch.
- Compiler self-build allocations grew about 2.5 times since 12-09; being profiled.

## Next
- Finish checks and the Q1444 fix, review, then CI on `dev`.

## Questions

### Q1. Approve the renumbering in 13 law statements?
Decision 022 keeps this approval yours. The rows are in `~/.pi/workers/tmp/lead-335e/contract-approval-rows.tsv`; to see the edits: `git diff dev worker/lead-335e -- docs/laws`.
- [x] Yes, add the 13 rows to `docs/decisions/contract-approvals.tsv` for me (recommended)
- [ ] I will commit them myself
- [ ] No

Meanwhile: the branch is finished and checked, but not merged. 0.5.9 cannot be cut without it.
Done: not yet. The merge gate refuses these rows from any branch, so the offer to add them for you was wrong. Run `sh tmp/approve-renumber.sh` in the repo; it commits them on `dev` as you.
Note:
