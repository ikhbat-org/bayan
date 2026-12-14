# 024 — Contract-diff gate: fixes from the landing review

Status: accepted 2026-12-15 (owner: "024 ok"). As built: item 1 skips only the `.byn` comparison, law Statement checks still run; item 4 means approval rows are added by a direct commit on `dev` (a branch merged into `dev` that changes the TSV is refused). Implemented: `feat/contract-diff-gate` merged into dev 2026-12-15 (rounds 1–2, suite passed on wp1).
Date: 2026-12-14
Release: unscheduled (0.5.6)
Sources: review of `feat/contract-diff-gate` b6bbb4ab2cc (8b32f88e81..b6bbb4ab2cc), decision 022

The landing review of `scripts/ci/contract-diff-check.sh` found three blocking problems and several weaker ones. Each pick
below is the conservative one; the writer implements it with a test per item.

| # | Problem | Pick applied | Other option |
|---|---|---|---|
| 1 | The dumper is `<base>`'s pinned bayan. dev has no `dump-contracts` yet, so the gate exits 2 and refuses the merge that lands it (and the first dev→main merge). | When `<base>`'s bayan has no `dump-contracts`, print `contract-diff-check: skipped, <base> has no dump-contracts` and exit 0. Happens once per target branch. | Build the dumper from `<head>` for that one merge (breaks "a branch cannot change its judge"). |
| 2 | The pinned bayan is keyed by `<base>`'s sha, so each merge into dev compiles the 21 MB `bootstrap/bayan.c` cold in the hook. | Pin to the newest commit at or before `<base>` that touched `bootstrap/` (the binary only changes there), so docs and test merges hit the cache. | Keep per-sha builds and accept the cost. |
| 3 | Approval rows are read from `<base>`'s TSV and matched against branch names at `<head>`. For dev→main, base=main and head=dev, so approved feature-branch rows are refused again. | When `<head>` is `dev` and `<base>` is `main`, also read rows from dev's TSV and match any branch name in them (rows on dev were merged by the owner's flow). | Owner copies the rows onto main with branch `dev`. |
| 4 | A branch can edit the gate script, `pinned-bayan.sh` or the approvals TSV and pass itself. | pre-merge runs `contract-diff-check.sh` and `pinned-bayan.sh` as `<base>` has them (`git show <base>:…` into tmp), and a branch whose diff touches `docs/decisions/contract-approvals.tsv` is refused unless its name is listed on `<base>`'s TSV as allowed to edit it. | Option (b) of 022 (signed approvals). |
| 5 | A new `\|\|` term beside unchanged base terms is called loosened. | `loosened` only when a base term is missing at head or a head `\|\|` term replaces a base term; a pure addition is `narrowed`. | — |
| 6 | No `refs/heads` at `<head>` (merging a remote ref or sha) gives an empty branch list. | Also take names from `refs/remotes/*` pointing at `<head>` (remote prefix stripped). | Owner passes names explicitly. |

LOWs (C-quoted paths, `(paren …)` reformatting, overload modifiers, `.test.byn` under src/) go to `work/todo.md`.
