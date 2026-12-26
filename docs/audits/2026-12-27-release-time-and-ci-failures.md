# Why releases, golden runs and CI are slow and fail often

Status: audit, no code changed
Release: unscheduled
Sources: GitHub runs from 2026-12-01 to 2026-12-23, plus nightly results to 12-26, `tmp/hosts/` logs of 12-18 to 12-26 and the test-time measurement of 12-19. Job causes come from GitHub annotations and logs of 210 run attempts (12 logs were gone); runner-hours count each job once. No CI or test run was started for this.

## Short answer

1. **`dev` goes too long without full CI.** Before 0.5.8 it took 340 commits (2,468 files) between two full runs. Six runs in a row then failed over 13 hours, several on the same tests each time.
2. **macOS runners are the bottleneck.** We get 5 at once. The macOS work in one green run needs 54–66 minutes on 5 runners, however fast everything else is. When GitHub is short of Macs, jobs are canceled without starting: 135 macOS jobs since 12-01.
3. **The caches cannot help where the time goes.** Bayān's own compiler is 80% of golden case time and C compilation 18%. Every compiler change invalidates every golden result, and CI does not use that cache at all.
4. **The same problems recur because the check that finds them runs last.** Leak, Fil-C and frozen-file checks do not run when work lands on `dev`, only in a release or a full CI run started by hand. The nightly runs that could warn us test `main`, not `dev`, and are mostly red.

## 1. CI history since 2026-12-01

| Workflow | Runs | Green | Failed | Canceled |
|---|---|---|---|---|
| ci.yml | 103 | 30 (21 on the first attempt) | 37 | 36 |
| release.yml | 72 | 31 | 20 | 21 |

- On `dev`, 2 of 16 ci.yml runs were green. Jobs used about 1,715 runner-hours. **64% (1,096) went to runs that did not end green.**

### Every job that did not succeed (1,249)

| Cause | Jobs | Runs | Meaning |
|---|---|---|---|
| Superseded | 589 | 38 | A newer push to the same branch canceled the run. Mostly release and batch PRs; 0.5.5's PR is the largest |
| Failed | 298 | 101 | A check failed; grouped below |
| No runner | 147 | 44 | GitHub never started the job; 135 are macOS |
| Canceled by hand | 143 | 15 | |
| Canceled, other | 39 | 24 | Used no runner time |
| Job time limit | 21 | up to 18 | 9 at 55 min, 7 at 30 min, 5 at 15 min |
| Runner lost | 12 | 8 | 11 are Linux golden shards at 48–52 min; none after 12-09 |

### The 298 failed jobs by root cause

A run can appear in several rows. Counts are jobs / runs. Eight one-off failures are left out.

| Root cause | Count | Dates | Fixed? |
|---|---|---|---|
| Golden cases differ | 76 / 16 | 12-02 to 12-21 | **Recurs.** In 11 runs a `run/` program's recorded C or its digest was stale |
| Script, `bayan`, repo, runtime and parity tests | 58 / not totaled | 12-05 to 12-21 | **Recurs**, see below |
| `windows-known-failures` | 55 / 55 | all month | **36 are false alarms**: Windows jobs were canceled, so reports were missing. 19 are real |
| Release version differs from `VERSION` | 22 / 5 | 12-11 to 12-18 | **Recurs**; one mistake fails up to 6 build jobs |
| Memory gate (15 MB worker limit) | 15 / 9 | 12-11 to 12-22 | **Came back** on 12-22, partly from compile errors rather than memory |
| Leak ratchet (LSan) | 14 / 14 | 12-13 to 12-22 | **Recurs.** Rows had been raised four times by 12-15 |
| `install-zig` on Windows | 12 / 4 | 12-09 | **Fixed** 12-10, no repeat |
| Laws, full tier | 8 / 8 | 12-05 to 12-22 | Different laws each time |
| Frozen files re-export | 8 / 8 | 12-09 to 12-21 | **Recurs.** The local `freeze-check.sh` passes without the row this job needs |
| Fil-C memory safety | 7 / 7 | 12-18 to 12-21 | Two cases caused five of them; fixed for 0.5.8 |
| Golden-commit and bootstrap-fresh | 6 / 5 | 12-04 to 12-18 | Recurred; `ship.sh dry-run` checks it first since 0.5.8 |
| Source and doc scans | 5 / 5 | 12-09 to 12-21 | Recurred; landings now run `api-index-check.sh` |
| Coverage, mutate and libc modes | 4 / 4 | 12-10 to 12-15 | Failed again in the 0.5.8 preflight |

Script tests that kept failing: `stdin-flags` (5 runs), `llm-eval` (5), `parity/run` (4 in a row), `result-cache-nightly` (4), `install-zig.test` (3). `result-cache-nightly.test.sh` had five fix commits from 12-10 to 12-18 and failed on 12-12, 12-16 and twice on 12-18. The last cause was in the test itself (`grep -q` with `pipefail`).

### Nightly runs nobody can rely on

All run on `main`, so they say nothing about `dev`.

- `result-cache-nightly`: **25 of 25 failed.**
- `bench-nightly`: failed on every run since 12-08 (19 in a row).
- `laws-nightly`: 14 of 25 failed, including the four since 0.5.8 shipped. The latest failure is the full-tree golden memory limit, on both systems.

### Time in a run

First-attempt green runs from 12-14 to 12-17 took 74–86 minutes. Green runs that needed re-runs took 110–524 minutes. The three green runs since 12-18 needed 2 or 3 attempts.

| Job (since 12-10) | Median run | Longest run | Main step (median) |
|---|---|---|---|
| macOS other parts | 46 min | 70 | Test 39 |
| Linux other parts | 38 | 49 | Test 28, LLM eval 3.5 |
| Windows golden shard (12) | 36, then **25 since 12-21** | 55 | Test 32, build 5 |
| macOS / Linux slow script tests | 36 / 36 | 47 / 41 | Test 32 |
| Linux golden shard (12) | 22 | 35 | Test 20, build 3 |
| macOS golden shard (12) | 18 | 39 | Test 16, build 3 |

**Queue, first attempts since 12-12:** macOS median 29 min (longest 85), Windows 16 (37), Linux 0 (35). A macOS golden shard typically waits longer than it runs.

**Worst case:** run 51069350054 (0.5.8) took 6 attempts and 12.5 hours. No test failed; macOS shards never got a runner.

## 2. Where golden time goes

Measured on wlt1, 16 cores, 8 jobs, `run/`, `emit-c/` and `diag/` only, just before the double front-end pass was removed (`docs/design/2026-12-19-test-time-budget.md`):

| Part | Share of case time |
|---|---|
| Bayān compiler | **80%** |
| C compiler | 18% |
| Linking, and running the programs | 1.3% and 1% |

- **C compilation is not dominant.** The exception is 14 cases that each compile the whole compiler: 156–202 s and about 1.3 GB apiece. They ran bayan-test01 out of memory at 8 jobs.
- `emit-c` is 95% of the case time: 7,800 cases, each running the compiler front end for about 0.64 s.
- **Is every case re-run after a compiler change? Yes**, though unchanged C output reuses compiled programs.
- A full golden suite took 42 min at 6 jobs. Split over two hosts it took 25 and 45 min.

| Cache | What it saves | Lost when | Limit in practice |
|---|---|---|---|
| Golden results | Passed cases | Compiler, runtime, `lib/std` or C compiler changes | Off in CI; skips exported cases; holds about 20,000 of 42,000+ cases |
| Golden programs | Compiled test programs, shared per host | The emitted C changes | Works, but only touches the C share |
| `BAYAN_RESULT_CACHE` | A whole part of `test.sh` | Any file in `src/`, `scripts/`, `tests/cases/`, runtime or `lib/std` changes | Off by default |
| Stage 1 compiler | The compiler build | `src`, bootstrap, `lib`, runtime or C compiler changes | Works, in CI too |

**Parallelism:** wp1 and wlt1 run 6 jobs, bayan-test01 runs 8, limited by memory (10–14 GB). CI uses 12 shards per system.

**Windows:** golden cases ran one at a time until 12-21 (322d587a6f). The new process pool cut the shard median from 37 to 25 min, and first caused 31 false failures in run 50735551065. Shards remain uneven: 16–30 min in the latest green run.

## 3. Promised and delivered

| Plan | Promise | Result |
|---|---|---|
| 024 CI speedups | 1. Build the compiler once per system | **Done** 12-11 and 12-18 |
| | 2 and 3. Fewer shards, balanced by measured time | **Not done**: still 12 per system. Local workers do use recorded times |
| | 4. Skip tests for docs-only changes | **Not done in CI**; done in the landing queue |
| 026 cache key; 029 own runners | Skip the front end on unchanged builds; golden shards on wp1 and wlt1 | **Both drafts**; 029 awaits your approval |
| 037 build speed | Fixes 0, 3, 4, 5 | **Merged** for 0.5.6 |
| Decision 026 | Fixes 6, 1, 2, 8 in 0.5.7 | Fix 1 (parallel script tests) landed 12-16 and fix 2 (`bayan test --jobs`) exists. **No commit or changelog entry found for 6 (shared `llm-eval` cache) or 8 (path-free cache key)** |
| 059 recovery of 0.5.8 | Same-commit green pair, then ship | **Shipped** 12-23, after local macOS shards were allowed to replace canceled ones |

- The double front-end pass in golden was removed on 12-19, with an estimated 35–50% gain. **CI does not show it:** the Linux shard median was 22.2 min on 12-18 and 21.2 on 12-21. The ownership verifier was switched on in golden runs the same day and may have used up the gain. Nobody has measured the two apart.
- `docs/lessons/for-ai.md` already records the frozen-file trap and the exact-commit rule. The frozen-file job failed 8 times anyway: a written lesson does not stop a landing, a check does.

## 4. Process costs

- **Finding failures one run at a time.** The six failed 0.5.8 runs were 4–15 commits apart after the first. One progress-line test was red in the first five, `parity/run` in the first four, and one Fil-C case in the first three.
- **Exact-commit rule.** Any new commit, docs included, voids the CI and release results. Each new pair costs 75–85 minutes at best.
- **Late release checks.** `preflight.sh` runs the memory gate, nightly modes and laws. It does not run LSan, Fil-C or frozen re-export, which failed the first 0.5.8 candidate or its `dev` runs.
- **Host runs, 12-18 to 12-26:** 94 golden runs (about 19 hours; 28 had failures) and 26 pre-push runs (5.4 hours). Only one pre-push reused an earlier pass. Eight commits had golden runs on more than one host; some were deliberate splits.
- **Bootstrap:** 228 of 4,783 commits changed `bootstrap/bayan.c`. At 2–3 minutes each that is 8–12 hours, plus merge conflicts.
- **Expected output:** 1,381 commits touched `tests/cases`. **35 of them made 80% of the 36,723 file changes**, mostly wording and style refreshes.
- **Stale reviews:** could not be measured. 56 commit subjects mention a re-review or later round, but nothing records which commit a review covered.

## 5. Ranked fixes

Savings are estimates from the numbers above. Effort is working time for whoever takes the fix, not measured.

| # | Fix | Expected saving | Effort | Wait until after 0.5.9? |
|---|---|---|---|---|
| 1 | **Run full CI on `dev` every night and at each freeze.** Fix every red job before the next run. Start by hand now, schedule later | Most of the 13 hours of serial failures seen in 0.5.8. Costs about 1,000 runner-min a night | None by hand; hours to schedule | **No.** Run it before the 0.5.9 renumbering and again after |
| 2 | **Run LSan, Fil-C and frozen re-export before the cut**, then add them to `preflight.sh` | One failed candidate, about 1–2 days in 0.5.8 | Commands exist; under a day to add | **No** to running them; **yes** to the script change |
| 3 | **On macOS, run only golden cases that can differ there** (`run/`, `cli/`, `emit/`). In 14 runs with case-level failures, 4 had macOS-only ones, all in `cli/` or `emit/`. Keep a weekly full run | Part of the 200–240 macOS golden runner-min per run (about 300 in all). Perhaps 10–20 min on a normal day, hours when Macs are short | 1–2 days, after measuring time per kind | Yes, it changes a release gate |
| 4 | **Make `emit-c` cases share one front-end pass per input** instead of one per case. First measure the verifier's cost | About a third of the time of the measured kinds, if it halves `emit-c` front-end work; other kinds are unmeasured | 3–5 days, uncertain | Yes, it changes the test runner |
| 5 | **Balance shards by recorded time** (plan 024, item 2) | 5–10 min on the longest golden shards. Little total time until fix 3 lands | 1–2 days | Yes |
| 6 | **Stop false alarms.** Report "not checked" when Windows jobs were canceled; check the version once before building; repair the nightlies or turn them off | 36 false failures and about 20 repeated ones a month; little run time, much triage | About a day | Yes, except deciding which nightlies to keep |

**Not recommended:** a faster linker (1.3% at most), more CI shards (runner limits set the time, not shard count) or a larger golden cache (compiler changes still empty it).

**Your decision:** plan 029 (own runners) also removes the macOS wait, but only with a Mac among them; wp1 and wlt1 cannot run macOS shards. The repository is public, so such runners must never accept pull requests from forks.
