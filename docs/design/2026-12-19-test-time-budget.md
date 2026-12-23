# Where `bayan test` time goes (golden `run/ emit-c/ diag/`)

Status: measurement and recommendation; no runner change beyond the opt-in timings
Release: 0.5.8
Snapshot: 2026-12-19, handoff `docs/handoffs/2026-12-19-test-runner-windows-vs-posix.md` (stage/058) §6 item 4, "measure before batching".

## How it was measured

- `BAYAN_TEST_TIMINGS=<file>` (new, `src/driver/timings.byn`): one TSV line per case, `case bayan-ms cc-ms link-ms run-ms hit
  total-ms phase`. `cc` is the C compile of `main.c` (plus the runtime object when built), `link` the link, `run` the wall time of
  children that are not the driver, `bayan` the rest of the case's wall time (driver start, front end, emit, the runner itself).
  Under it the build cache compiles `main.c` with `-c` and links in a second call, so the two are timed apart; unset, nothing changes.
- `scripts/hosts/time-budget.sh [jobs]` on **wlt1** (16 cores, 22 GB, Debian WSL; the C compiler is the pinned zig 0.17.0, `zig cc`;
  `cc` there is gcc 14 but `src/driver/cc.byn` prefers zig): stage 1 of this commit, then `bayan test tests/cases --jobs 8 --only run/
  --only emit-c/ --only diag/` with a fresh `BAYAN_SCRATCH_DIR` (cold program cache) and again warm. zig's global cache is the host's
  shared one (`~/code/.hosts/zig-cache`), as in a landing. A test job of another clone shared the host during part of the run.
- bayan-test01 (15 GB) could not run it at `--jobs 8`: 8 of the 14 whole-compiler compiles at once peak at ~1.3 GB each and the
  run's cgroup was OOM-killed at 5, 6 and 12 GB caps.
- Times are per-case wall times summed over the 8 workers ("CPU-s" below, though a child's own threads are not counted twice).

## Cold run (fresh program cache), `--jobs 8`

Wall **1726 s** (10126 passed, 6 pending): prebuild ~880 s, run phase ~845 s.

| phase / kind       | cases | total s | bayan s | cc s | link s | run s |
|--------------------|------:|--------:|--------:|-----:|-------:|------:|
| prebuild (emit-c)  | 7814  | 7059    | 4965    | 2089 | 4      | 0     |
| run: emit-c        | 7800  | 5293    | 5293    | 0    | 0      | 0     |
| run: run/          | 836   | 632     | 105     | 226  | 167    | 141   |
| run: diag/         | 1496  | 10      | 10      | 0    | 0      | 0     |
| **all**            |       | 12995   | 10373   | 2315 | 171    | 141   |

Distribution of a case's total: prebuild p50 495 ms, p90 882, p99 930, max 202 s; run phase p50 561 ms, p90 880, p99 1118, max 40 s.
Builds that missed the cache: 845; link per build p50 206 ms, p90 241 ms; C compile per build p50 247 ms, p90 328 ms.

Slowest 20 (s, total = bayan + cc + link + run): the 14 `emit-c/SelfhostEmitter*` / `SelfhostDefault*` / `CollectionLiteral*`
prebuild cases, each one whole-compiler program (13.5 MB of C): 156–202 s, of which cc 130–174 s, bayan 23–29 s, link 0.2–0.4 s;
then `run/leak-shape-map` 40 s, `run/leak-shape-list-control` 21 s, `run/leak-shape-owned` 12 s (the program's own run time), and
three `emit-c/SelfhostDefaultT10Tests` cases at 20–36 s, all bayan (in-process emit of large inputs). Full list: `tmp/tb-cold.an`
of the run (not kept in git).

Idle tail: the ideal at 8 jobs is 7059/8 = 882 s prebuild plus 5936/8 = 742 s run, 1624 s against 1726 s wall, so ~100 s (6 %) is
imbalance. The 14 compiles of 130–200 s in 8 slots overlap the prebuild's other work, so they add only ~100 s of wall (cold −
warm); the slot that draws two of them ends last.

## Warm run (same program cache)

Wall **1619 s** (10126 passed, 6 pending), only 107 s (6 %) under cold. Another clone's tests shared wlt1 during it (load 12–13
on 16 cores), so its bayan times run ~20 % high; the shape is what matters.

| phase / kind       | cases | total s | bayan s | cc s | link s | run s |
|--------------------|------:|--------:|--------:|-----:|-------:|------:|
| prebuild (emit-c)  | 7814  | 6325    | 6325    | 0    | 0      | 0     |
| run: emit-c        | 7800  | 6014    | 6014    | 0    | 0      | 0     |
| run: run/          | 836   | 161     | 39      | 7    | 0      | 122   |
| run: diag/         | 1496  | 11      | 11      | 0    | 0      | 0     |

830 of 831 `run/` builds hit (one script case misses by design). Prebuild p50 783 ms, p90 1188, p99 1797, max 2.9 s; run phase
p50 650 ms, p90 957, p99 1260, max 53 s (`SelfhostDefaultT10Tests/SitesJson…`, in-process). Slowest 20: the three
`SelfhostDefaultT10Tests` json/mutate cases (33–53 s, bayan), then `run/leak-shape-*`, `run/io-run-timeout*` (5–32 s, the program's
own run or its timeout by design). Idle tail: ideal 6325/8 + 6187/8 = 1564 s against 1619 s wall, ~55 s.

**The warm prebuild builds nothing and still takes ~800 s of wall**: it recomputes the programs of all 7814 emit-c cases (front end
per case) to learn that every one is cached.

## Answers

1. **Does link dominate? No.** 171 s of ~13,000 s (1.3 %); 206 ms per program at p50. Batching cases into one program to save links
   would save at most ~20 s wall at `--jobs 8` and costs isolation. Not worth it.
2. **C compiler flags.** Golden programs build in the case's `// mode:`, `safe` by default: `zig cc -mcpu=baseline -std=c11 -fwrapv
   -ffp-contract=off -w -O2 -DBYN_NDEBUG` (`src/driver/cc.byn` `ccFlags`); only `// mode: debug` cases get `-O0 -g`. For the small
   `run/` programs cc is 226 s in all (p50 247 ms), so `-O0` saves little there (and changes what `safe` tests). For the 14
   whole-compiler programs `-O2` is the whole tail: 2089 s of cc. Probe on wlt1 (contended), `zig cc -c` of the
   whole driver's C (22 MB, larger than the cases' 13.5 MB): `-O0` 62 s and 1.36 GB peak, `-O1` 354 s, `-O2` 282 s and 2.49 GB.
   `-O0` is ~4.5x faster and half the memory, so those 14 at `-O0` would take ~30–40 s each instead of 130–175 s (~1600 CPU-s less
   cold), and bayan-test01 could run them at `--jobs 8`. They would no longer test the `-O2` build of the C, which the release build
   and CI's stage 1 already cover. `--split-c` (design `2026-12-19-per-module-c-cache.md`, not built yet) would cut the same cost by
   compiling the modules in parallel and reusing unchanged ones; worth measuring once it exists.
3. **Linker.** zig cc links with its own LLD; neither `ld.lld` nor `mold` is installed on the hosts, and with link at 1.3 % a faster
   linker would save under 1 %. `-fuse-ld` is not worth adding.
4. **Program cache sharing.** The golden runner sets `BAYAN_CACHE=<scratch>/cache` (`goldenEnv`, `tmp/cache` in the clone), so the
   program cache is per clone: a new landing clone starts cold, a reused clone stays warm (`in-clone.sh` keeps ignored files). zig's
   own cache is host-wide (`ZIG_GLOBAL_CACHE_DIR=~/code/.hosts/zig-cache`). The program key (`t9Key`) is the compiler version, mode,
   flags, C compiler and its identity, the runtime and the C source, not the bayan binary, so a host-wide cache is sound and
   concurrency-safe (rename into place, 037 fix 0). The cold − warm difference is what a shared cache gives a fresh clone: 107 s of wall (~6 %) here,
   ~2300 CPU-s of cc+link, because the bayan work (below) is paid either way. A fresh zig cache costs another ~40 s once (zig builds
   crt/glibc on first link; seen in the probe).
5. **Spawn overhead.** A `run/` case is two driver-side processes (the `bayan build` child and the program): its bayan time
   (driver start + front end + emit of a small program) is p50 125 ms cold and 42 ms warm (cache hit), the program's run p50 1 ms.
   Starting the driver is ~5 ms (`bayan --version` x20: 103 ms; `/bin/true` x20: 56 ms), a small program ~2 ms: process start is
   not a cost worth engineering for.
6. **Prebuild vs run.** Cold: prebuild 54 % of case time (7059 s), run 46 % (5936 s). The prebuild's bayan part, 4965 s, is the
   `cases` pass recomputing every emit-c case's programs (front end per case) to find what to build; the run phase then does the
   same front-end work again for the 7800 emit-c cases (5293 s). emit-c is 95 % of all case time.
7. **The test compiler** is stage 1 built by stage 0 with `build --mode safe`, i.e. `-O2` (`scripts/bootstrap-build.sh`); it is
   not a debug build, so the bayan time is not an `-O0` compiler being slow. Per emit-c case it is ~0.64 s in each phase, nearly all
   in-process (the prebuild and run workers do not start the driver per case), so it is compiler work, not process start.
   bayan time is ~80 % of all case time cold (10,373 of 12,995 CPU-s) and ~98 % warm.
8. **Run time** of the programs is negligible: 141 s cold, 122 s warm, of which ~100 s are the `run/leak-shape-*` and
   `run/io-run-timeout*` cases whose length is by design.

## Next three changes, ranked

1. **Do not compute the emit-c cases twice.** The prebuild's `cases` pass runs every emit-c case's front end to plan its programs
   (4965 CPU-s cold, 6325 warm) and the run phase runs it again (5293 / 6014). Skip the pass when the plan's keys are all cached
   (warm), or keep what it computed for the run phase. Expected: the warm prebuild, **~800 s of 1619 s wall (~45–50 %) warm**,
   ~550–600 s cold (~35 %). The largest gain; the most code (goldenprograms.byn, golden.byn's prebuild).
2. **Longest-first prebuild, and the 14 whole-compiler programs at `-O0` or split.** Start those 14 first, one per slot (the cheap
   part; recorded times or a list of their keys suffice). Expected: ~100 s cold wall (cold − warm is 107 s, the ceiling of anything
   that touches cc), nothing warm. Building them at `-O0` (owner's call: they stop exercising `-O2`) adds ~1600 CPU-s less and
   halves their memory, which is what lets bayan-test01 run cold at `--jobs 8`.
3. **Host-wide program cache for landing clones** (`BAYAN_CACHE` or `BAYAN_SCRATCH_DIR` under `~/code/.hosts/`, size-capped as the
   zig cache in `in-clone.sh`). The key is content-addressed and the cache is concurrency-safe. Expected: cold → warm for every fresh
   clone, ~100 s wall at `--jobs 8` on this selector set (more on slower hosts, and the 14 big compiles are paid once per change
   to the emitted C instead of once per clone).

Not recommended: case batching (link 1.3 %), mold/lld (not installed; same 1.3 % ceiling), `-O0` for `safe` `run/` programs (cc
p50 247 ms, the same at `-O0` in the probe: 220 ms; it is zig cc's own start and cache check, not optimisation).
