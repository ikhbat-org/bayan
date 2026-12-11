# Brief (ccc): cache the compiled runtime object (`bayan-rt.o`)
Status: not built: premise does not hold (see *Findings*, ccc 2026-12-11); owner decision open
Release: unscheduled
Sources: docs/handoffs/2026-12-11-2317-neon-ci-speed.md, src/driver/cc.byn

**Branch:** `feat/rt-object-cache`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal
Every native build compiles `bayan-rt.c` again (`src/driver/cc.byn`, `ZigOrCc.compile`, the `runtimeArgs` run before the
link). The runtime text is the same for every program built by one compiler binary, so each golden case, `bayan run` and
`bayan test` pays one full runtime compile for nothing. Neon's CI speed review (2026-12-11,
`docs/handoffs/2026-12-11-2317-neon-ci-speed.md`, rows 2 and D1) ranked caching it second: an estimated 250–500 s off the slowest CI jobs.

Cache the object, keyed by everything that changes its bytes:
- the runtime text (`runtimeHeader` + `runtimeSource`),
- the compiler command (`compiler`, from `t5FindCompiler()`) and the compiler's identity (its `--version` output, or the
  resolved path plus size/mtime if `--version` is too slow; measure and say which you picked),
- mode, resolved target triple, and every flag from `ccCommon` / `ccFlags`.

Use the existing hash (`src/driver/sha256.byn`) and the existing cache root (`cacheData()` in `src/driver/cache.byn`),
under a new `runtime/` folder: `<cacheData>/runtime/<key>.o`.

## How
1. Read `AGENTS.md`, `docs/memory-leaks.md` (a cache must be bounded: say the bound and how it is enforced; keep at most
   N objects, oldest removed, N small, e.g. 8), `src/driver/cc.byn` (l.237-345), `src/driver/cache.byn`.
2. On a hit, copy (or hard-link where the OS allows; copy is fine) the cached object into `dir/bayan-rt.o` and skip the
   runtime compile. On a miss, compile as today, then publish into the cache atomically: write `<key>.o.tmp-<pid>` and
   rename it over `<key>.o`. A failed or partial compile must never be published. Two processes missing at once must
   both end with a correct object (parallel golden workers do this).
3. The compile still runs in `dir` with the same arguments, so `-ffile-prefix-map={dir}=.` keeps the object independent
   of `dir`; confirm that by building twice in two different dirs with the cache off and comparing the objects
   (`cmp`). If they differ, say so and key on `dir` too rather than guess.
4. `BAYAN_RT_CACHE=0` turns the cache off (document it where the other `BAYAN_*` variables are listed in the spec / docs;
   find the list with grep, do not invent a new page). `bayan clean` and `bayan cache stats` must account for the new
   folder (extend them, keep their existing output for an empty `runtime/`).
5. Golden harness: find how `tests/cases` sets `BAYAN_CACHE` per case (grep `BAYAN_CACHE` in `src/driver/golden*.byn`).
   If each case gets its own cache, the runtime cache is never shared; give the harness one shared runtime cache per run
   (a separate variable, e.g. `BAYAN_RT_CACHE_DIR`, pointing into the run's scratch root), so per-case program caches
   stay isolated. Golden cases that use a fake `BAYAN_CC` script and count or print compiler calls must keep their
   expected output: either the key differs for them (it includes the compiler command) or the case already expects two
   runs; check every case whose `BAYAN_CC` script logs its arguments and say what you found.
6. Tests: unit tests for the key (each input changes it), hit/miss, the atomic publish (a `.tmp-*` left behind is never
   read), the bound, `BAYAN_RT_CACHE=0`. One `run/` or CLI case through the real entry point showing a second build of a
   different program reuses the object (observable through `bayan cache stats` or a fake `BAYAN_CC` that logs calls).
   Run the touched selectors: `bayan test tests/cases --only '<kind>/<class>/'` for each class you touch, plus the
   `src/driver` test blocks you touch. Do not run the full suite. Break-check: disable the hit path (change the file's
   length), see the hit test fail, restore with `git checkout --`.
7. Measure: time `bayan test tests/cases --only 'run/'` (or a 200-case slice) with `BAYAN_RT_CACHE=0` and with the cache,
   same machine, one run each after a warm-up; report both numbers.
8. Source and tests in separate commits (source first, then tests, then expected-output files naming the source sha).
   Do not regenerate `bootstrap/bayan.c`. Conventional prefixes, no AI attribution. Push the branch.

## Report (last message)
The change, the key and the bound, test results with counts, the break-check result, the two timings, the `BAYAN_CC`
cases found, anything left open.

## Findings (ccc, 2026-12-11, `feat/rt-object-cache`; nothing built)
Measured on Linux x64, 4 CPUs, stage 1 from `scripts/bootstrap-build.sh`, `BAYAN_CC` a wrapper that logs each call and
runs `/usr/bin/cc` (cc, not zig: zig is not installed here).

1. **The runtime object is already cached.** Every real build (`bayan build`, `run`, `test`, `dist`, `mutate`) goes
   through `t9Build` (`src/driver/cache.byn`), which calls `t9RuntimeObject`: `<cacheData>/runtime/<rkey>/bayan-rt.o`
   with a `.sha256`, keyed by compiler identity, command, flags and runtime text, published by directory rename and
   evicted with the programs (`t9Evict`). `ZigOrCc.compile` (`src/driver/cc.byn`), the function this brief targets, is
   called only by the unit tests in `src/driver/cc-t29.test.byn`. A cache there would save no CI time.
2. **The golden `run/` class shares it.** `goldenEnv` gives every `run/` case one `BAYAN_CACHE` (`<scratch>/cache`).
   `bayan test tests/cases --only 'run/'` (691 cases, 688 passed, 3 pending, 30.3 s): 666 program compiles, **3** runtime
   compiles (2 debug, 1 release; cold-cache races between workers), 691 `--version` identity probes (one per process).
   `--only 'run/a'` from an empty cache: 25 program compiles, 4 runtime compiles (all release, the race).
3. **Where the runtime is compiled again**: cases with their own cache. `style/` (22 cases, 13.8 s): 14 runtime
   compiles for 14 builds (`style-cache/<shape>`). `cli/` (4525 cases, 204 s): 90 runtime compiles for 420 builds
   (exported cases with `BAYAN_CACHE=<cwd>/cache`, `goldenexport.byn`). About 104 per golden run here; one `cc` compile
   of `bayan-rt.c` takes 2.7 s at `-O2` and 0.7 s at `-O0 -g` on this machine, so at most ~3–4 CPU-minutes, less in wall time
   over the workers, and only if those cases may share a runtime object. Some of them test cold-cache behaviour, so
   sharing the object could change what they check.
   (The 117 `cli/` failures in that run come from the logging wrapper changing `BAYAN_CC`; `cli/SelfhostDriverT3Tests/`
   without it: 34 passed, 36 pending.)
4. The 250–500 s estimate (Neon review row 2) assumed one runtime compile per case. Rows 2 and D1 of
   `2026-12-11-2317-neon-ci-speed.md` should be re-ranked from measurements on the CI runners (zig, Windows), as its own
   step 1 says.

Options for the owner: (a) close this brief; (b) a narrower brief: let per-case caches in `style/` and `cli/` share
`<cacheData>/runtime/` (e.g. a `BAYAN_RT_CACHE_DIR` read by `t9Runtime()`), after checking which of those cases expect
a cold runtime compile; (c) measure the per-process `--version` probe on the CI runners (691 per `run/` pass).
