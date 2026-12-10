# Result: independent review of `fix/lows-mutate-fuzz`
Status: done
Release: unscheduled
Sources: `docs/handoffs/2026-12-10-1723-ccc-review-lows-mutate-fuzz.md`

Branch `review/lows-mutate-fuzz` (off `dev` 2c43b5909), merge of `fix/lows-mutate-fuzz` (e0e5ecb53, 6 commits; reviewed
range `3176f1a7d..e0e5ecb53`). Brief: `2026-12-10-1723-ccc-review-lows-mutate-fuzz.md`.

Counts: HIGH 0, MEDIUM 1 (fixed), LOW 6 (to `work/todo.md`).

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| MEDIUM | scripts/ci/script-tests.sh:27, tools/fuzz/region-gen-check.test.sh | The only test of the disk bounds that close the fibers-fuzz MEDIUM ran in no suite (not in `script-tests.sh`, not in `scripts/test.sh`); it also needs a coreutils `timeout`, which macOS lacks by default. | A later edit drops the cache cleanup or the ENOSPC stop and nothing fails; wp1 fills its disk again. | ran: `grep` finds the test nowhere; with `timeout` hidden from PATH the unwired test fails `no timeout command (coreutils)` | fc3f6eaca |
| LOW | tools/fuzz/region-gen-check.sh:96 | `nospace` greps only `No space left on device`; the driver's own write failure prints `An input or output operation failed.` | A driver-side ENOSPC is caught only through the 64 MiB `df` threshold. | read (IoError `.other` text); ran: an 1.2 MiB tmpfs run stopped with exit 2 through the assembler's message | todo |
| LOW | tools/fuzz/region-gen-check.sh:156 | A failing case keeps its run outputs uncut beside the cut copies. | Many large-output findings still grow the disk until the stop. | read; the stub test asserts the uncut copy stays | todo |
| LOW | tools/fuzz/region-gen-check.test.sh | The run-output stop (:129) and the `df` threshold are untested. | A break in either passes the test. | read | todo |
| LOW | tools/mutate-plan.byn:155 | `alternatives` keeps `{x{a,b}.byn` whole; Python's `expand` expanded the inner group first. | The path-or-name rule sees the unexpanded pattern; no task line has such a pattern today. | read (Python at 451cab00c, `scripts/selfhost/mutate-batch.sh:48-50`) | todo |
| LOW | tools/mutate-plan.byn:460 | No `.permissionDenied` row in the read-error test. | The `[Errno 13]` text can drift unnoticed. | read | todo |
| LOW | src/driver/mutate.byn:762 | The `--jobs` workers' directory is now swept by name after an hour without a write. | A mutant whose limit passes an hour (baseline over about 40 min) loses its directory mid-run. | read (`sweepStale` cache.byn:1084, `t13ExternalLimit` mutate.byn:618) | todo |

Checked and confirmed, not findings:
- `mutationRun` recreating the work directory matches `MutationRunner.cs:41-47` at 3a58221a1 (the `csharp-final` commit).
- Case builds go to `<cache>/v1/programs` (`t9Programs`, cache.byn:181): a real fibers run (seed 7, 3 cases, built driver) left 4.7 MB there without the cleanup line and nothing with it; the runtime stays.
- ENOSPC stop on a real 1.2 MiB tmpfs: exit 2, `out of disk space ... at case 0`.
- The branch's "not a defect" for the worker that stops at an unstartable site (mutate.byn:748): the parent panics at the first missing outcome in site order, so dropped later sites change nothing. Agreed.
- Python's `expand` and `OSError` text (451cab00c) match the port for the recorded cases (`PASS mutate-plan 12 cases`).

## Tests (Linux x86-64, driver built from this branch with the bootstrap/ seed as pinned-bayan.sh does)

| command | result |
|---|---|
| `bayan test --package src src/driver --only 'mutate t29'` | 10 passed |
| `... --only 'mutation-runner'` | 4 passed |
| `... --only 'mutate --binary'` | 3 passed |
| `bayan test tools/mutate-plan.byn` | 3 passed |
| `bayan test tools/fuzz/region-meta.byn` | 12 passed |
| `bash scripts/parity/run.sh mutate-plan` | PASS 12 cases |
| `bash scripts/selfhost/mutate-batch.test.sh` | PASS |
| `bash tools/fuzz/region-gen-check.test.sh` | ok (also with `timeout` hidden from PATH) |
| `bash scripts/ci/script-tests.test.sh` | all passed |
| `bash scripts/ci/bash32-parse.test.sh` | PASS (bash -n skipped: no bash 3 here) |
| real `region-gen-check.sh ... 7 3 --family fibers --seeds 1` | 3 compiled, 0 failures, exit 0 |
| `bash scripts/ci/golden-commit-check.sh 2c43b5909..HEAD` | clean (6 commits) |

## Break-checks (each reverted, seen failing, restored with `git checkout --`)

- mutate.byn `Io.createDirectory(workDir)` in `mutationRun` removed: "mutation-runner: a work directory swept before ..." fails (`excluded.length` 1).
- mutate.byn worker `Fs.setModified` removed: "mutate t29: a worker touches its directory ..." fails.
- mutate.byn empty-`BAYAN_MUTATE_JOBS` guard removed: "mutate --binary: --jobs 1 and --jobs 4 ..." fails at mutate.test.byn:160 (needs a driver rebuilt from the reverted source, since the test runs `BAYAN_EXE`).
- region-meta.byn BYN3217 dropped from `allowedCodes`: 1 of 12 fails.
- mutate-plan.byn `names` without `alternatives`: 1 of 3 fails; `readTasks` back to one Errno 2 text: 1 of 3 fails.
- region-gen-check.sh: end-of-case cache cleanup removed, passing-output removal removed, `keep` replaced by `cp`, build-log stop removed: each fails the stub test with its own message.
- fc3f6eaca: the test without the `timeout` stub fails on a PATH with no `timeout`; `script-tests.sh list` names the test once.

## Conflicts

None: the merge of `fix/lows-mutate-fuzz` into the branch was clean.

## Open points for the owner

- `tools/fuzz/region-meta.byn` and `src/driver/mutate.byn` fail `bayan format --check`, as on `dev` (2c43b5909); not from this branch.
- bootstrap/ not regenerated (the landing does it).
