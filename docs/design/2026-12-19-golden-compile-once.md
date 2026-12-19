# Compile once: the golden prebuild merged into the run phase

Snapshot: 2026-12-19, design, the fair test and the landed implementation (`src/driver/golden.byn`, b9qs).

Companion to `2026-12-19-test-time-budget.md` (dev), change 1 ("Do not compute the emit-c cases twice"), option (c).

## Before

`bayan test --jobs N` ran two prebuild passes (`--golden-prebuild`, phases `prebuild` and `cases`) before any worker started:
every exported case's programs were planned (the program key hashes the driver and the 3 MB of src/ a program reads) and built,
then each case's `--golden-case` child planned them again. Warm, the passes built nothing and still took ~800 s of a ~1,620 s
run on wlt1.

## After

- A worker runs an exported case's child with `BAYAN_GOLDEN_NO_BUILD=1`. A program not built yet makes `goldenProgram` fail with
  `goldenUnbuilt`; the child exits 76.
- The worker (`goldenResult`) then builds the case's programs in a child `bayan test --golden-build <kind> <name> <input>
  <buildMs>` (so the worker does not hold what a build reads; its 15 MB bound stays), outside the case's time limit, and runs
  the case again with a fresh limit. The build ms go to the result (`GoldenResult.buildMs`), the workers' `built-<k>` files and
  the history's build column.
- One process builds a key at a time: `<key>.lock` beside the entry, made with `Rt.Internal.createExclusive` and written with a
  unique owner token (`<pid>:<monotonicNanos>`); only the owner whose token is still in the lock may remove it. Others poll
  (`sh -c 'sleep 0.1'`; on Windows, which has no `sh` or non-fiber sleep and runs `--jobs 1`, a `version` start of the driver)
  until `prog` or `failed` exists. A lock older than `buildMs` is atomically renamed aside first so at most one waiter takes over;
  after twice `buildMs` of waiting a process builds anyway without claiming lock ownership (the rename into place keeps the first
  entry). `goldenProgramsSweep` removes locks older than `goldenBuildLimitMs`.
- On retry after `goldenBuildInChild`, `goldenResult` passes `build: false` so a case never builds inside its own time limit; if
  its program is still missing, it fails with `program build failed or timed out`.
- Recorded case wall times (`ms-<k>` / history) subtract `r.buildMs` (when `>= 0`) so build/wait time does not pollute case timing;
  `built-<k>` is written only when the worker actually built (not on deferred/waited cases).
- With history, parallel claim order (`goldenOrderWithBuilds`) places cases with recorded build times ahead of other non-failed
  cases, slowest build first, while keeping case order when cold without history.
- What proved wrong: with plain waiting, a cold run on a fresh clone (no history, so cases are claimed in case order) put all 8
  workers on one program's lock at a time, the whole-compiler programs (150-200 s each) built one after another with 7 workers idle
  (measured on wlt1: 1,497 cases in 10 s, then 1,864 after 500 s). Fix: a worker's build child does not wait
  (`BAYAN_GOLDEN_NO_WAIT`, exit 77); the case is put off (`deferred-<k>` in the jobs directory) and the worker goes on with other
  cases, running its put-off cases (waiting then) before it exits a batch. The serial path waits as before.
- Warm, a case's key is computed once (in its child). Cold, a case whose program is missing computes it three times (child,
  build child, child again); there are about 70 distinct programs, so that is a few hundred cases at most.

## Numbers (wlt1, `golden run/ emit-c/ diag/ emit/`, --jobs 8, 12G, --no-shared-cache)

Test wall time as `bayan test` reports it (the run's own line); wlt1 was shared with other golden runs, load 15-22 throughout,
so these are rough.

| Run | Commit | Cases | Wall | Note |
|---|---|---|---|---|
| speed1 base, cold | 700883d18d | 10,132 | 3,313 s | prebuild passes as before |
| compile once, cold | 3118d7df42 | 10,133 | 3,301 s | |
| compile once, warm | 3118d7df42 | 10,133 | 1,185 s | 2,240 served by the result cache |

Each run had the same load-only time-outs (SitesJson, `run/leak-shape-map`) and no other failure. Cold, compile once is not
faster under this load: the cc work is the same and the host was CPU-bound. The fair comparison below replaces these numbers.

### Fair comparison (wlt1 idle, 2026-12-19 evening)

Same host, one run at a time, each started only when the 1-minute load was below 2; `bayan test tests/cases --no-cache
--jobs 8 --only run/ emit-c/ diag/ emit/`. Each clone has its own zig caches. "Cold" is a fresh program store and no
history; "warm" keeps the program store; "cold with history" is a fresh program store with the previous run's timing
history (the order a developer's second run gets). Scripts: `tmp/fair/` in the coordinator checkout.

| Run | Base 700883d18d | Compile once 1855bd67e4 | Saved |
|---|---|---|---|
| Cold | 1,639 s | 1,498 s | 141 s (9%) |
| Warm | 1,240 s | 645 s | 595 s (48%) |
| Cold with history | 1,293 s | 697 s | 596 s (46%) |

Both sides passed the same 10,127 cases (6 pending) in every run. The warm saving is close to the ~800 s the second
prebuild pass cost (§Before); cold, the cc work dominates and the saving is small. Decision: land.
