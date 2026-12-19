# How `bayan test` runs cases: Windows vs macOS and Linux

Status: explainer for the owner (2026-12-19), answers "what happens on Windows vs Mac/Linux"
Release: 0.5.8 (context for Q1411)
Sources: src/driver/test.byn:1456-1580, src/driver/golden.byn:1515-1820, docs/design/2026-12-19-fiber-test-runner.md, Neon review 2026-12-19

## The short version

- Every test is a **separate program**. Bayān compiles each test block or golden `run/` case into a native
  executable and runs it as a child process. That isolates tests well, because one crash can't take down the others.
- **On macOS and Linux**, `bayan test` starts several **worker processes** at once, by default one per CPU up to 8,
  using the system shell `sh`. Each worker runs tests one after another, so with 6 workers six tests run at any moment.
- **On Windows** there is no `sh`, so the pool code is turned off and tests run **one at a time**. That is where a
  fiber pool would bring a real 3–6x speedup.
- On macOS and Linux the CPUs are already busy about 75–78% of the time, so a fiber pool could recover at most
  about 1.3x there. Getting more speed needs different techniques (section 4). A research worker is surveying how
  Rust, Go, Zig, LLVM and others do it.

## 1. What one test costs

```
  a test case (.byn)
        │
        ▼
  ┌───────────┐   ┌──────────┐   ┌──────────┐   ┌──────────────┐   ┌─────────┐
  │ bayan     │──▶│ C code   │──▶│ C        │──▶│ native exe   │──▶│ run it, │
  │ compiles  │   │ (.c)     │   │ compiler │   │ (child proc) │   │ compare │
  └───────────┘   └──────────┘   │ + linker │   └──────────────┘   │ output  │
                                 └──────────┘                      └─────────┘
       fast           fast          SLOW (most of the time)        fast to medium
```

The C compile and link step dominates. The suite already caches built programs: a case whose inputs are unchanged
reuses its executable, so a warm run mostly costs the "run it" box.

## 2. macOS and Linux today: a pool of workers

```
                     bayan test --jobs 4
                            │
                            ▼
                 writes the case list to a temp dir
                            │
              starts `sh` with 4 background workers
         ┌──────────────┬──────────────┬──────────────┐
         ▼              ▼              ▼              ▼
     worker 0       worker 1       worker 2       worker 3        (each a separate bayan process)
     case 0         case 1         case 2         case 3          4 cases run at the same time
     case 4         case 5         case 6         case 7
     case 8         ...            ...            ...
```

Code: the shell script that starts the workers (simplified from `testPoolScript` in `src/driver/test.byn`):

```sh
for k in 0 1 2 3; do
  bayan --test-worker "$dir" "$k" &   # & = run in the background, don't wait
done
wait                                  # wait for all 4 to finish
```

### Two ways to share the work

**Test blocks** (`bayan test` on `.byn` files) **claim** cases. Every worker walks the whole list and grabs whatever
nobody has taken yet. A claim is creating a file that may exist only once:

```bayan
for line in cases.parts(by: "\n") {
    let claim = Path.combine(dir, $"claim-{index}")
    continue unless Rt.Internal.createExclusive(claim)   // someone else took it: skip
    // ... run case `index` ...
}
```

**Golden cases** (`tests/cases/...`) are **dealt out like cards** in advance: case 0 to worker 0, case 1 to
worker 1, and so on (`slices[i % n]`). The trouble is that cases take different amounts of time:

```
  dealt out in advance (golden today)          claimed on the fly (test blocks)
  ───────────────────────────────────          ────────────────────────────────
  worker 0 ████████████████████ done           worker 0 ██████████████ done
  worker 1 ████████ idle........               worker 1 ██████████████ done
  worker 2 ██████████ idle......               worker 2 █████████████ done
  worker 3 ██████ idle..........               worker 3 ██████████████ done
           └── the run ends when the                   └── everyone finishes at
               slowest worker does                         about the same time
```

That idle tail is the 22–25% of unused CPU we measured. lead-api-y2mk is switching golden runs to claiming now,
which is Q1411 (d).

## 3. Windows today: one at a time

Windows has no `sh`, so `bayan test` turns the pool off (`src/driver/test.byn:1456`):

```bayan
if Target.os is .windows {
    return $"bayan: warning: `--jobs {n}` is ignored: tests run one at a time on Windows\n"
}
```

```
  Windows, 8 CPUs:

  CPU 1  case0 case1 case2 case3 case4 case5 case6 case7 ...   ← all the work
  CPU 2  (idle)
  ...
  CPU 8  (idle)
```

With 8 CPUs, 7 sit idle. That is the real 3–6x loss.

### What a fiber pool fixes on Windows

Fibers are Bayān's own lightweight tasks. **One bayan process** can start and wait on many child programs at once,
with no `sh` needed. `bayan mutate` already does this on Windows (`src/driver/mutate.byn:935`). Roughly:

```bayan
scope {
    for k in 0..workers {
        spawn {                                   // one fiber per worker slot
            while let index = nextUnclaimedCase() {
                let child = Io.start(exe, args: [caseArgs(index)])
                let output = child.takeStdout()   // waits without blocking the others
                record(index, output, child.wait())
            }
        }
    }
}   // the scope ends when every fiber is done
```

```
  Windows with a fiber pool, 8 CPUs:

  bayan (one process)
   ├─ fiber 1 ──▶ child: case0 ──▶ child: case8  ...
   ├─ fiber 2 ──▶ child: case1 ──▶ child: case9  ...
   ├─ ...
   └─ fiber 8 ──▶ child: case7 ──▶ child: case15 ...
```

Neon recommends this for 0.5.9: Q1411 (b), go.

## 4. Why fibers don't help macOS and Linux, and what would

On macOS and Linux the `sh` pool already gives the parallelism that fibers would. Swapping it for fibers changes
**who waits on the children**, not **how many run**, so it would be the same speed with more risk. Interrupt
handling (Ctrl-C) is built around the process group of the `sh` pool.

Real gains come from doing **less work** or **less waiting**:

| Idea | What it means | Rough gain | Status |
|---|---|---|---|
| Claim instead of deal | Workers take the next free case, so none sit idle at the end | up to ~1.3x | being built (lead-api-y2mk) |
| Longest first | Remember how long each case took and start the slow ones first | removes the long tail | candidate |
| Skip unchanged | Don't rerun a case whose program and inputs are byte-identical to a passing run | large on re-runs | candidate (programs are cached; results are not) |
| Batch compile | Compile many small cases into one C file or executable, as Rust and Zig test harnesses do | fewer C compiles and links | candidate; less isolation |
| Faster C step | `--split-c` per-module object cache, `-O0` for tests, a faster linker | cuts the slowest box | `--split-c` being built (lead-api-3ivg) |
| More machines | Shard across wp1 + bt01 + wlt1 (already done for CI) | ~linear | in use |

The research worker (research-api-duou) is writing a cited survey of how other ecosystems do this to
`~/research/2026-12-19-test-runner-speed/`. I'll turn its top picks into a short proposal.

## 5. What other ecosystems do (research, 2026-12-19)

The cited survey is in `~/research/2026-12-19-test-runner-speed/` (28 sources). The parts closest to Bayān:

| Project | How its own compile-and-run tests are run | Caches results? |
|---|---|---|
| Go (`test/` dir) | each case is its own compile + link + run, in parallel, gated at the CPU count for memory | yes for `go test` in general: same binary + same inputs → reuse the result; `-count=1` turns it off |
| Rust (compiletest, UI tests) | parallel per test; skips reruns when the compiler artifacts are unchanged, `--force-rerun` overrides | partly |
| Zig | test binaries talk to the build runner over `--listen=-` and run tests by index; the compiler test matrix is batched ~100 per invocation, "a stopgap until unit test concurrency is implemented" | no |
| LLVM `lit` | process pool; default `--order=smart` runs **last-failed first, then slowest first** from `.lit_test_times.txt` | no |
| Rust nextest | one process per test, all binaries in parallel: 1.37x–3.38x over `cargo test`, median ≈2.2x (vendor-measured) | no |
| Buck2 | explicitly does **not** cache test results | no |
| Bun / Deno | Bun: workers take whole files, `--timings` sorts by duration; Deno: `--changed` runs only affected modules | no |

Nobody batches many compiler test cases into one binary by choice: Zig calls its batching a stopgap.

## 6. Proposal for macOS and Linux (ranked)

1. **Claim instead of deal** (golden): being built now (lead-api-y2mk). Up to ~1.3x on full runs.
2. **Last-failed first, then slowest first**, the `lit` model. Record each case's time in `tmp/` after a run and
   order the case list by it next time. It is small and builds on step 1. It also gives failures within seconds
   when iterating, which matters more day to day than total time.
3. **A result cache**, the Go model. Skip a case when the compiler binary hash, the case's files, its expected
   files and the runtime version all match a recorded pass. `--no-cache` and CI always run everything, so a cache
   bug cannot hide a regression where it counts. This is the large win for local re-runs after a small change.
   Risk: a wrong key hides a regression locally, hence the compiler-binary hash (any compiler change invalidates
   everything).
4. **Measure before batching.** Time the compile, C compile, link and run phases on bt01. Batch only if link time
   dominates; the isolation cost is real and nobody does it by choice.
5. Persistent workers: already partly there (each worker runs 100 cases before restarting, for memory).

Steps 2 and 4 are low-risk and I will start them after step 1 lands; step 3 (result cache) waits for the owner.
