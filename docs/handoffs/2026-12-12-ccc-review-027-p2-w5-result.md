# Result (ccc): independent review of 027-p2-w5 (`.compute`, wave 4)
Status: done; branch `review/1212-027-p2-w5` pushed, not merged. 0 HIGH, 1 MEDIUM (fixed), 5 LOW (to `work/todo.md`).
Release: unscheduled (lands when ready)
Sources: `docs/handoffs/2026-12-12-ccc-review-027-p2-w5.md` (the brief), `docs/handoffs/2026-12-11-1700-ccc-027-p2-w5-compute.md`
(its Status and Questions), `docs/specs/027-concurrency/027-plan.md` (*Phase 2 — Approved*, P1, P2, P4, P6, P7, P9, P10),
`docs/specs/027-concurrency/027-spec.md` (R15–R17), `docs/specs/027-concurrency/027-tasks.md` (T217–T295 as ticked)

## Merge

`git merge --no-ff origin/feat/027-p2-w5-compute` (tip `de3f81d260`) into `review/1212-027-p2-w5` (tip `c2fd80cee`):
1d3768c11. One conflict:

- `bootstrap/bayan.c`: took the feature's side. Its stage 0 builds the merged `src/driver`
  (`scripts/bootstrap-build.sh` OK). The landing regenerates it.

Auto-merged without conflict: `src/driver/runtime.byn`, `src/driver/diagdocs.byn`, `runtime/tests/run.sh`,
`tests/cases/FREEZE.tsv`, `src/driver/golden.byn`. `scripts/selfhost/gen-driver-files.sh --check` passes on the merged
tree, so the generated files match the merged runtime and docs. `runtime/` and `bootstrap/` runtime copies are identical.

## Findings

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| MEDIUM | `tests/cases/run/` (14 new cases); `runtime/bayan-rt.c:9268` | The 14 new run cases that place a child on a compute worker have no `// os: unix` line. On Windows, `byn_worker_ensure` panics ("worker threads beyond worker 0 are not supported on Windows yet", P2W5-6, P2W1-4). The affected cases are `compute-cancel`, `-collectall`, `-first-failure`, `-join-string`, `-limit`, `-timeout`, `-untrusted-arg`, `cancel-source-across-workers`, `channel-across-workers`, `io-evented-nested-workers`, `panic-two-workers`, `stdout-lines-whole`, `symbol-intern-workers` and `workers-percore`. | After landing, every Windows golden shard reports these cases as new failures, and the `windows-known-failures` job fails. `tests/windows-known-failures.txt` must stay empty for 019. | read: the `_WIN32` branch of `byn_worker_ensure`; `goldenOsSkip` (`src/driver/golden.byn:2280`); `.github/workflows/ci.yml` (the Windows test step and the known-failures job). The new cases that do not place a worker are not marked: the inline `compute-under-blocking`, the `simulated-*` cases, the dynamic traps and `workers-four-main`. | 0bd9a69a4 (inputs), 59f8d2cf4 (expected output from running) |
| LOW | `src/semantics/codes.byn:1090` | BYN6024 says `ref` for an `out` parameter: "cannot take `ref count`". | The message names a modifier the code does not use. | ran: `diag/compute-ref-argument.diag`, second report | todo |
| LOW | `runtime/bayan-rt.c:9389` | A deadlock that involves a `.compute` child hangs silently. Worker 0 waits on its inbox while any compute worker has started. | A parent parked on `join()` of a child that waits on `send` to a full channel never panics. The same program with a plain `scope` panics with D7's text. Planned for T257 (debug builds only). | ran: probe, plain scope exit 134 with the deadlock text; `.compute` killed by `timeout 20` | todo |
| LOW | `runtime/bayan-rt.c:11682` | When the child is on the canceling worker itself, `byn_scope_cancel_child` looks it up with `byn_worker_find`. That lookup misses a child whose spawn message is still in this worker's own inbox. | No case fails today: the cancel point emitted after every `spawn` drains the inbox first. A runtime caller that spawns without that check would drop the cancel. This is a fragile invariant. | ran: a nested `.compute` scope on a one-worker pool with an early `return` was canceled correctly; read: the code | todo |
| LOW | `src/emitter/cprint/program.byn:681` | Only `bayan run` sets `oneIoWorker`, so a `#!` script built with `bayan build` gets `.perCore` I/O workers. P9 says scripts keep one. | No effect in phase 2: I/O workers beyond 0 never start. | read | todo |
| LOW | `src/emitter/main-t29.test.byn:7` | The test blocks share `tmp/t29emi-main/` and rewrite it while they run in parallel. Not from this diff. | `emitter t29: main's options and their exit codes` failed once on an empty `ok/main.byn`. It passed alone and on two reruns. | ran | todo |

Tried and not counted (shown wrong by a probe; each probe is under `tmp/probe/`):
- A `provide io:` (Blocking, and `Io.Evented(workers: 2, compute: 1)`) inside a compute child returns normally. I
  suspected it would not, because an own worker's loop waits for its stop.
- Relocation at the join was checked under ASan (leaks on) and TSan with no reports:
  - `d1`, ASan 3 runs, TSan 5: a `{string, List<string>}` result; a moved `List<string>` argument; `limit: 2`; a
    nested `.compute` scope in a compute child; an early `return` that cancels a spinning child.
  - `d2`, ASan 5 runs, TSan 5: failures whose payload is `string` + `List<string>`, as a first failure and collected;
    a collected failure never joined.
- A cancel to a child whose spawn message has not been drained is covered by the post-spawn drain (LOW above).

Tasks against their done-when lines:
- Each ticked task meets its line: T233, T234, T284, T236, T295, T235, T271, T237, T238, T281, T221, T266, T222,
  T223, T232, T268, T272. T217 is correctly left unticked.
- Two tasks are partly met:
  - T221's "scripts use one I/O worker" has no `cli/` case of its own. Scripts take `runProgram`'s path, which
    `BayanRunUsesOneIoWorker` covers.
  - T268's "overrides take effect" is shown by T272's trace, not by the run case (P2W5-10).

## Tests (stage 1 built from the merged tree, Linux x86-64)

| Command | Result |
|---|---|
| `bayan test tests/cases --only 'run/'` (before the fix) | 708 passed, 3 pending, 0 failed |
| after the fix: `run/compute-`, `run/cancel-source-across-workers`, `run/channel-across-workers`, `run/io-evented-`, `run/panic-two-workers`, `run/stdout-lines-whole`, `run/symbol-intern-workers`, `run/workers-`, `emit/` | 8, 1, 1, 4, 1, 1, 1, 2, 1 passed; 0 failed |
| `run/simulated-compute`, `diag/compute-`, `diag/scope-`, `cli/WorkersManifestTests/` | 2, 4, 4, 2 passed |
| `bash runtime/tests/run.sh` | 68 ok, 0 failed, 17 skipped |
| `bayan test --package src src/semantics` | 500 passed |
| `bayan test --package src src/emitter` | 618 passed, 1 failed (the flaky t29 block, LOW); rerun 619 passed |
| `scripts/ci/diagnostic-codes.test.sh` | ok (436 codes, 436 docs) |
| `scripts/ci/freeze-check.sh` | ok (57611 frozen files) |
| `scripts/ci/golden-commit-check.sh HEAD~2..HEAD` | clean |
| `scripts/selfhost/gen-driver-files.sh --check` | exit 0 |

The golden runner reuses cached results: the `run/` pass took 31 s. A probe confirmed the re-recorded case runs from
its own source: `panic-two-workers` panics at line 9.

Not run: `sem/`, `diag/` beyond the selectors above, `scripts/test.sh --only bayan` (only the `src/semantics` and
`src/emitter` blocks ran), `emit-c/`, Windows, T260.

## Break-checks

- MEDIUM fix: not possible here. `// os: unix` has no effect on Linux. The failure the fix prevents is the panic on a
  Windows runner, which this session cannot run. Evidence is by reading, as in the table.

## Open points for the owner

1. Windows now has no `.compute` run coverage. Remove the 14 `// os: unix` lines when P2W1-4's Windows worker threads
   land.
2. The Questions where the option taken is not the plainly conservative one:
   - P2W5-7: `Uptime` and `Symbol` are added to P10's sendable table. This is additive and safe by P8. The
     conservative option was to leave them out and rewrite the two cases.
   - P2W5-4 and P2W5-8: with no worker set (an `Io` held in a variable), a `.compute` child runs on the current
     worker. A child that spins without suspending then starves its parent. The alternative is to panic.
3. `CHANGELOG.md:11` still has the stray `||||||| 3fb514c446` line (P2W5-11). It predates this branch; it is dev's to
   remove.
4. `docs/lessons/for-ai.md`, named by the brief, does not exist in the repo. The coordination board
   (`~/Developer/ikhbat.org/coordination.md`) is not reachable from this cloud session; nothing was posted there.
5. The two sides each bumped the runtime to version 12 for different changes: dev's `Test.tempDir` scratch change and
   the feature base's change. The merged runtime has both, as 13. The driver does not key anything on the number.
