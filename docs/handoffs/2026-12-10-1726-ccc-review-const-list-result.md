# Review result (ccc): `feat/test-cases-const-list` (T18 part 1)
Status: done; fixes on `review/const-list`, ready for the landing gate (0 HIGH, 0 MEDIUM open)
Release: unscheduled
Sources: docs/handoffs/2026-12-10-1726-ccc-review-const-list.md (brief), docs/handoffs/2026-12-10-1432-test-cases-const-list.md,
the branch's progress-log entry, spec §20, Q1329 and Q1330 (numbered Q1328 and Q1329 on the branch), `work/todo.md`

Scope: `git diff 22a947698..607a4139f -- . ':!bootstrap/bayan.c'` (4 commits: df1ecf115 feature, 53062680c expected files,
bd3b625ee driver test, 607a4139f docs), 42 files. Two lenses: correctness, then consequence (callers of `TestBody`,
`TestSymbol.nightly`, `t11ParseBuildOptions`, the golden runner's `.args`, `--mutate`, `--jobs`, CI gates). The branch marks no
`work/todo.md` line resolved.

## Findings

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| HIGH | tests/cases/FREEZE.tsv | The branch adds 11 expected files and changes `diag/cases-not-constant.diag` without manifest rows; `freeze-check.sh` refuses the tree, and ci.yml:70 runs it on every push. | CI fails on the branch and on `dev` after the merge (`kind run: 603 cases, manifest 599`). | ran: `freeze-check.sh` exit 1 on the merge (13 refusals), exit 0 on its dev parent | 1bdc78fdb |
| MEDIUM | src/driver/mutate.byn:118 | `bayan test --mutate` runs every test block, `@nightly` ones included, unmutated and against each mutant; `--nightly` has no effect there. §20: `@nightly` leaves the block out of `bayan test`. | A slow `@nightly` sweep runs once per mutant in the mutation gate; a failing one is reported "does not pass unmutated; left out". | ran: probe `tmp/cl/p4`, stderr `test slow nightly does not pass unmutated; left out` | b4852420b (fix), 9e566ba26 (expected) |
| MEDIUM | src/driver/test.byn:610 | After `bayan test --nightly`, the rerun hint is `bayan test --only "<name>"` without `--nightly`; that command selects the failed `@nightly` block, skips it, runs 0 tests and exits 0. | A developer or script runs the printed rerun line and gets a green run that ran nothing. | ran: `run/test-nightly-run.test.stdout` line 9 shows the hint; the hint run gives `running 0 tests ... (1 nightly skipped ...)`, exit 0 | b4852420b (fix), 9e566ba26 (expected) |
| LOW | src/driver/main.byn:152 | `bayan help test` does not list `--nightly`, which the `running` line tells the user to pass. | A user looks for the switch in help and does not find it. | read | todo |
| LOW | src/semantics/compile.byn:1533 | A second `@nightly` or `@pairwise` on one test is accepted silently; a second `@cases` is BYN1016. | `@pairwise @pairwise test …` compiles with no diagnostic. | ran: probe `tmp/cl/p5` | todo |
| LOW | src/semantics/compile.byn:1613 | `@cases(name)` over an empty `const` list declares no case and reports nothing (as `@cases()` already did). | A test whose list was emptied never runs, silently. | ran: probes `tmp/cl/p5`, `tmp/cl/p6` | todo |
| LOW | src/driver/test.byn:402 | `--only <a @nightly block>` without `--nightly` runs 0 tests, exit 0 (Q1330's pick: `--only` does not override `@nightly`). | A scripted `--only` run passes vacuously. | ran: probe `tmp/cl/p1` | todo |

Checked and held (ran, probes in `tmp/cl/`): the greedy all-pairs set covers every pair (7 parameters 3/4/2/3/4/2/1: 18 rows,
0 missing pairs); `@pairwise` cases keep their place among plain tests and across two files of one module; `@nightly` with
`@cases` skips and runs every case; `--nightly --only` selects a nightly case; const lists of negative integers and floats; an
element that does not fit the parameter type (`300` for `u8`) is BYN2203 once, at the list, not once per case; every reader of
`TestBody.caseArgument` (binder only) handles `fromList` and `pairwiseAt`; no existing `.test.byn` run case had a `.args` file
before the golden runner started passing it to `test`; `--jobs` runs only `selected`, which already drops nightly blocks.
Expected files were recorded with `BAYAN_UPDATE=1` (53062680c names its driver, df1ecf115); they pass on the merged driver.

## Tests run (linux x64, driver built from the merge with the seed `bootstrap/bayan.c`, cc)

- Golden selectors on the fixed driver: `run/test-cases` 2/2, `run/test-pairwise` 1/1, `run/test-nightly` 2/2, `diag/cases-` 7/7,
  `diag/pairwise` 1/1, `diag/test-attribute-misplaced` 1/1, `diag/serial` 3/3, `cli/MutatorTests/` 17/17,
  `cli/NightlyMutateTests/` 2/2 (new).
- `bayan test --package src src/semantics`: 457 passed.
- `bayan test --package src src/driver` (full, driver from the merge): 1159 passed, 18 failed, 3 pending. None from this change: 3
  (`generics t29` ×2, `diag, manifest and diag-json cases`) fail the same way on the dev parent 2c43b5909 in this container;
  12 are unreadable-entry tests that root defeats, 1 needs zig (`out/dist.tree`, macos-arm64), 2 hit the 60 s limit (L023, L025).
- On the fixed driver, the touched driver blocks (`--only` refuses each option, mutation-runner, mutate, pool:, testCommand): 55 passed.
- `bash scripts/ci/diagnostic-codes.test.sh`: ok (394 codes, 394 docs).
- `bash scripts/ci/freeze-check.sh` and `freeze-check.sh HEAD`: exit 0 (exit 1 before 1bdc78fdb).
- `bash scripts/ci/golden-commit-check.sh 22a947698..607a4139f`: clean (4 commits); over `origin/dev..HEAD`: clean (45 commits).

## Break-checks

Driver built with `src/driver/mutate.byn` and `src/driver/test.byn` as of b4852420b^ (6 lines removed), restored with
`git checkout --`:
- `cli/NightlyMutateTests/`: 1 passed, 1 failed (`MutateLeavesOutNightlyBlocks`, `expected.stderr` line 1).
- `run/test-nightly-run`: 1 failed (`expected line 9: … --only "slow sweep" --nightly`, actual without `--nightly`).
- FREEZE.tsv: `freeze-check.sh` on the merge before 1bdc78fdb exits 1 (above).

## Conflicts resolved (merge ce6e0607f)

`CHANGELOG.md`, `docs/bayan-progress-log.md`, `docs/bayan-questions.md`: both sides kept, dev's first. `dev` had taken Q1328
(the `bayan mcp` question), so the branch's Q1328 and Q1329 are now Q1329 and Q1330 in the questions table and entries, spec §20
and the branch's progress-log entry.

## Open points for the owner

- Q1329 (`@cases(constList)` scope) and Q1330 (`@pairwise`/`@nightly` corners) stay open; the LOW on `--only` follows Q1330.
- `work/todo.md` on `dev` (2c43b5909) holds a stray merge marker line `||||||| 592196e58e` near the main-fiber-stack LOWs; not
  from this branch, left as is.
- `bootstrap/bayan.c` is not regenerated (the landing does it).
