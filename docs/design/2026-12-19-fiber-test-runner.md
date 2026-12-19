# Fiber-scheduled `bayan test`: is the 3–6x there?

Status: design, recommends no-go for the 0.5.8 rewrite; a Windows-only follow-up is a go (see *Recommendation*)
Release: 0.5.8
Snapshot: 2026-12-19, design before code (decision 032 item "fiber-scheduled `bayan test`"; plan
`docs/plans/2026-12-16-057-060-lawh-bayancc-filc-roadmap.md` §3 row 4, "Test & mutation suites: 3–6x faster"). Open questions: Q1411.
Review: Neon (not reachable from this worker; see *Open questions*). Measurement script:
`docs/design/assets/2026-12-19-fiber-test-runner/time-jobs.sh`.

## Today

The plan row says the runner uses "sequential/forked loops" that fibers would replace. It already runs N processes at once, on
POSIX, in two pools, both started through `sh` under `Rt.Internal.runGroup` (spec 029 T9, R6: the `sh` leads a process group the
runtime sends SIGTERM on an interrupt).

**Test blocks** (`bayan test <dir|file>`, `src/driver/test.byn`):

- Every block runs as a **child process** of the built test executable: `runTest` (`src/driver/test.byn:1297`) calls `Io.run`
  with `timeout:` (`:1318`), so each stream keeps its first and last 64 KiB (docs/memory-leaks.md, catalog row "`Io.run` buffers").
- `testWorkers` (`:1465`): `--jobs`, default the CPU count capped at 8; 0 (serial, in this process's loop) on Windows, for one
  block, for `--jobs 1`, and nested in a pool's worker.
- `testPoolRun` (`:1503`) writes `cases`/`serial`/`config` and runs `testPoolScript` (`:1494`): N `bayan test --test-worker`
  processes, each **claiming** blocks dynamically by `Rt.Internal.createExclusive(claim-<i>)` (`testWorker`, `:1554`), then the
  `@serial` worker, then an optional `--test-watch` progress process on `/dev/tty`. Results come back as `result-<i>` files.
  So test blocks already have a dynamic work queue; only the queue's transport is files instead of a channel.

**Golden cases** (`bayan test tests/cases`, `src/driver/golden.byn`):

- `goldenJobs` (`:1665`) runs `goldenWorkersScript` (`:1515`): phase *prebuild* (N `--golden-prebuild` processes, two
  sub-phases, each compiling a balanced slice of the shared programs with `cc`), then N `--golden-worker` processes. Worker k
  runs the cases whose index is k mod N (**static** slices, `goldenWriteSlices` `:1525`).
- Per case: lex/parse/diag/emit/emit-c cases run **in the worker process** (the compiler as a library, CPU-bound); run/ cases
  run the prebuilt program as a **child** (`Io.run`); cli/ cases run the driver as a child.
- Each worker exits 75 after `goldenWorkerBatch` = 100 cases and the script restarts it (`:1520`): a process keeps what it
  allocated (34 GB for one process over the full tree, 2026-11-18). This is a memory bound, not a scheduling choice.
- Progress (`BAYAN_TEST_PROGRESS=1`) is a detached `sh` loop that polls the directory every 5 s and writes to
  `/proc/$PPID/fd/2` (Linux only; `goldenMonitorScript`, `:1757`).
- Windows has no `sh`: cases run one at a time (`goldenWorkerOne`); test blocks run serially.

**Mutation** (`bayan mutate`, `src/driver/mutate.byn`) already uses fibers on Windows: `t13Workers` (`:971`) does
`scope { spawn t13RunWorker(...) }` per worker, each `Io.start` + drain/capture fibers + `child.wait()` (`:935`). POSIX keeps
the `sh` pool for the interrupt group.

## Where the time goes

Measured on wp1 (6 CPUs, shared host, `--mem 6G`), stage 1 of this commit, `bayan test tests/cases --only run/` with a cold
program cache, `time-jobs.sh` (prebuild/run split from the `BAYAN_TEST_PROGRESS` lines):

| `--jobs` | wall | prebuild | case phase | CPU (user + sys) | busy cores | peak RSS (GNU time `%M`) |
|---|---|---|---|---|---|---|
| 3 | 90.9 s | ~5 s | ~86 s | 145.5 + 68.5 s | 2.35 of 3 (78%) | 197 MB |
| 6 | 55.8 s | ~6 s | ~50 s | 177.7 + 74.8 s | 4.5 of 6 (75%) | 197 MB |

wp1 has 16 CPUs and was shared (load 11.6 at the start), so absolute times are noisy; 836 cases, 831 passed, 5 pending. The
prebuild was ~5 s in both runs: the programs came from the build cache, which `rm -rf tmp/cache` did not clear, so this measures
the case phase. Doubling the workers gave 1.63x; the pool keeps 75–78% of its workers busy.

Reading: wall time is the children's work (the driver building and running each case's program); the parent only waits. The
idle 22–25% (worker tail, 100-case restarts, file I/O) is the most any scheduler can recover: at best ~1.3x, not 3–6x. A run/ case is a child process whatever schedules it, so a fiber in the parent replaces a `sh` `&` with an
`Io.start` and saves nothing per case: process start, `cc`, and the program run are the same. The only scheduling loss today
is the **tail of the static mod-N slices** (the last worker still running while the others idle) and the 100-case restarts
(one driver start, ~tens of ms, per 100 cases).

## What fibers would change

Design: the parent (already under `Io.Evented(workers: 1)`, spec §13.1) runs
`scope(limit: N) { spawn producer(jobs: Sender<Job>); for k in 0..N { spawn worker(k, jobs: Receiver) } }`, each worker fiber
`Io.start`-ing one `--golden-worker`/`--test-worker` child (or one child per case), taking stdout/stderr through bounded
readers as `t13CaptureStderr` does, `child.wait()`, and writing its result into the parent's list by index.

- **Parallelism:** unchanged on POSIX (N children either way). Phase 1 has one worker thread, so in-process cases (diag/emit)
  cannot run in parallel inside the parent; they must stay in child processes. Fibers do not add CPU.
- **Load balance:** a channel gives dynamic claiming. Test blocks already have it (claim files); golden does not. The same gain
  is available without fibers by switching `goldenWorkersScript` to claim files.
- **Windows:** the real gain. Today Windows runs golden and test blocks serially; a fiber pool of `Io.start` children (as
  mutate's `t13RunWorker`) gives N-way there: up to ~N x on Windows CI, which is the 3–6x the plan row hoped for, on one OS.
- **Progress:** a fiber can print progress itself on every OS instead of the `/proc` trick.

## Risks

- **Memory (docs/memory-leaks.md rules):** the parent stays an orchestrator; per-case results must be written by index and
  not accumulated as whole outputs: N concurrent captures at 2 x 64 KiB each (bounded readers, as `t13StderrKeep` but at
  64 KiB), fiber stacks bounded by `scope(limit: N)` (1 MiB reserved each; the 16-stack cache). The 100-case worker restart must
  stay: a long-lived in-process case runner still grows. A bound block in `src/driver/bounds.byn` would be required.
- **Interrupts/cancel (spec 029 R6, `test-interrupt.test.byn`):** today SIGINT reaches one group (the `sh`). With `Io.start`
  each child leads its own group; the runtime forwards fatal signals to every live child (`byn_child_on_fatal`,
  `runtime/bayan-rt.c:11239`) and the drop of a `Child` kills its tree. The 2 s no-survivor guarantee and the
  "child ignores SIGTERM" fixture must be re-proved for the fiber path; the nested `bayan test` case (depth grace) too.
- **Output ordering:** results are already re-read in case order (`goldenJobs` loop, L040/L041 tests); a fiber pool keeps that
  by writing results per index. Streaming "FAIL" lines would be in completion order, as the monitor's are today.
- **Windows:** `Child.read` is `BYN_IO_UNSUPPORTED` on Windows until 027 T123 (`runtime/bayan-rt.h:1097`); mutate's Windows
  path uses taken pipes (`takeStdout`/`takeStderr`), which the pool must use too. Not testable on the hosts this worker has.
- **Spec:** §13 says "The compiler's own source uses none of this section", yet `mutate.byn` already does (Windows arm). A
  fiber runner widens that; the sentence needs a revision (Q1411 c).

## Is 3–6x real?

No, not on POSIX. The parent is not the bottleneck: both pools already run `--jobs` N children (default 4 for golden,
CPU count up to 8 for blocks), and each case is a child process whatever schedules it. The plan row compared against a serial
loop that only exists on Windows and under `--jobs 1`. Expected POSIX gain from a fiber rewrite: the golden tail (a few
percent, at most the 22–25% idle measured above), nothing for test blocks. Expected Windows gain: close to min(N, cores) x for
both, since Windows runs serially today.

## Recommendation

- **No-go** for replacing the POSIX `sh` pools in 0.5.8: no speedup to win, and it reopens the spec 029 interrupt guarantees.
- **Go (follow-up, not 0.5.8 step 2 here)** for a Windows-only fiber pool mirroring `t13RunWorker`, gated like mutate's
  `Target.os is .windows` arm, with a run on a Windows host and a bound block. It is not testable from wp1/wlt1, so it is not
  "contained" for this item.
- **Cheap POSIX win instead:** make golden workers claim cases (`createExclusive(claim-<i>)`, as `testWorker` does) rather
  than take k mod N, removing the tail. Separate change, no fibers.
- Update plan row 4: "Windows: ~N x; POSIX: tail only".

## Open questions

Neon review was not reachable from this worker; these are Q1411 in `docs/bayan-questions.md`: (a) agree that the POSIX
rewrite is no-go; (b) Windows fiber pool for golden and test blocks in 0.5.9, with which Windows host; (c) revise spec §13's
"the compiler's own source uses none of this section" now that `mutate.byn` uses `scope`/`spawn`; (d) golden claim files instead
of mod-N slices as a separate perf item.

## Claim files (Q1411 (d), 2026-12-19)

Done as the cheap POSIX win above: `goldenWorker` (`src/driver/golden.byn`) no longer runs `cases-<k>` (line i in
`cases-(i % n)`). `goldenWriteSlices` also writes the list in 100-line `chunk-<c>` files; a worker reads one chunk at a time
in an arena (so it never holds the 5.9 MB list, docs/memory-leaks.md), resumes at its `next-<k>` cursor, takes case i only if
`Rt.Internal.createExclusive(claim-<i>)` succeeds (as `testWorker`), writes its number into the claim, and exits
`goldenWorkerMore` after 100 *claimed* cases; each case keeps its own arena. `goldenJobs` attributes a missing result to the
worker in `claim-<i>` (unclaimed cases get every worker's stderr). The second prebuild phase keeps its static `cases-<k>`
slices (prebuild is ~5 s of a run/ pass; its slices are balanced by count, 020 T2). Windows' serial path is unchanged
(`goldenWorkerOne`, one worker claims every case). Results and report order are unchanged: results are still read by index.

`time-jobs.sh 8` on bayan-test01 (12 CPUs, `--mem 14G`, load ~1.5–3 at the start, warm build cache), `--only run/`, 836 cases:

| commit | wall | cases done at +20 s |
|---|---|---|
| before (2ffd5484b8, mod-N slices) | 35.7 s | 616/836 |
| after (claims), run 1 | 30.7 s | 615/836 |
| after (claims), run 2 | 25.7 s | 651/836 |

The first 20 s match (same throughput); the gain is the tail: the last ~220 cases take ~16 s with fixed slices, 6–11 s with
claims. One before run and two after runs on a shared VM, so read it as ~1.15–1.4x on the case phase, in line with the ~1.3x
bound estimated above.
