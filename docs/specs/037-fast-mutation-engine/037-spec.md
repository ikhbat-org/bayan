# 037 — Fast Built-In Mutation Engine (Faster Than Stryker.NET)

Status: draft
Release: unscheduled (proposed 0.5.7 / 0.5.8, builds on spec 013, spec 020, spec 027)
Sources: `docs/specs/013-test-tooling/013-spec.md`; `docs/specs/020-test-result-cache/020-spec.md`; `docs/specs/027-concurrency/027-spec.md`; `src/driver/mutate.byn`; Midad `scripts/mutate.py`

## Problem

Bayān already ships a built-in mutant-schemata engine (`bayan test --mutate` and `bayan mutate`,
spec 013, `src/driver/mutate.byn`) that compiles all mutants into **one native binary** behind a
runtime switch (`BAYAN_MUTANT=<id>`) and filters tests by site coverage. That already avoids
Stryker.NET's MSBuild/Roslyn per-batch overhead, **but six bottlenecks keep it far slower and less
ergonomic than its potential**:

1. **Process-per-mutant overhead:** every mutant spawns a fresh OS process even for sub-millisecond
   unit tests (~5–15 ms fork/exec × thousands of mutants).
2. **Broken parallelism on Windows:** `mutate.byn` spawns workers through `/bin/sh` (`mutateWorker`),
   so `--jobs N` silently degrades to `1` on Windows (`Windows has no sh to start mutant workers`).
3. **No incremental / git-diff mode:** every run mutates the whole package instead of only functions
   or lines touched since a base commit (`--since <ref>` / `--changed`).
4. **No mutant result cache:** unchanged mutants with unchanged covering tests are re-executed on
   every commit instead of reusing Spec 020 content-hashed results.
5. **No fail-fast test ordering:** covering tests run in declaration order rather than fastest /
   highest-kill-rate first, wasting time running slow tests before a 1 ms unit test kills the mutant.
6. **No equivalent-mutant pruning or IDE integration:** trivial equivalent mutants (e.g., `x + 0`,
   dead stores, redundant bounds) inflate noise, and survivors are not surfaced in `bayan-lsp` or an
   interactive HTML report.

Because of these gaps, downstream repos like Midad still fall back to ad-hoc Python scripts
(`scripts/mutate.py`) that create git worktrees and recompile per mutant.

## Goals

- Beat Stryker.NET by **10x–50x** end-to-end on equivalent codebases:
  - **1 native compile** (mutant schemata) + **in-process execution** for pure/non-crashing tests +
    **Spec 027 fiber-scheduled worker pool** across all CPU cores on macOS, Linux, and Windows.
- Sub-second to few-second PR mutation feedback via `--since <ref>` (git-diff scoping) + Spec 020
  content-hashed mutant caching.
- Zero external frameworks, zero Python scripts: `bayan test --mutate` is the single mutation engine
  for Bayān, Lawh, Midad, and user projects.

## Non-goals

- Mutating `unsafe` / FFI blocks without explicit opt-in (`--include-unsafe`) — UB inside a mutant
  must stay isolated in a subprocess.
- Changing the v1 `<binary>.sites.json` schema incompatibly (additions are backward-compatible).

## Requirements

- **R1 — Cross-platform Spec 027 worker pool (`--jobs N`, default = logical CPUs):**
  Replace the `/bin/sh`-based `mutateWorker` fan-out in `src/driver/mutate.byn` with a Spec 027
  `scope` + `Channel<MutantJob>` worker pool that runs identically on macOS, Linux, and Windows.
- **R2 — Two-tier mutant execution (in-process fast path + isolated fallback):**
  - Pure / `Io.Simulated` unit tests run **in-process** inside persistent worker processes by setting
    the thread/process mutant slot (`byn_active_mutant = id`) and resetting per-test arena + panic
    handler (`setjmp`/`longjmp` or panic hook), eliminating fork/exec per mutant (**10–50x** speedup
    on unit-test suites).
  - If a mutant triggers an OS signal (`SIGSEGV`, `SIGABRT`), infinite loop (timeout), or touches
    process-global state (`process`, `fs`, `unsafe`), the worker marks it `killed`/`timeout`,
    respawns cleanly, and continues.
- **R3 — Incremental / diff-only mutation (`--since <git-ref>` and `--changed`):**
  Restrict active mutant sites to functions/lines modified since `<git-ref>` (or uncommitted diff
  for `--changed`). Emit only those sites into the schemata binary for near-instant PR checks.
- **R4 — Content-hashed mutant result cache (Spec 020 integration):**
  Key each mutant's outcome on `sha256(compiler_version, mutant_site_ir, covering_test_ir_hashes)`.
  Unchanged mutants hit the cache in `< 1 ms`; `--no-cache` bypasses it (and `BAYAN_RESULT_CACHE=off`
  is always respected for releases per Spec 020 R13).
- **R5 — Fail-fast adaptive test ordering:**
  Record per-test duration and kill count during the baseline coverage pass; for each mutant, run
  covering tests sorted by `fastest-first` (with recent killers prioritized) and stop immediately on
  the first failing assertion.
- **R6 — Equivalent-mutant pruning & richer operators:**
  Prune provably equivalent or redundant mutations at schemata-build time (e.g., `x + 0`, `x * 1`,
  unreachable statements, constant-folded tautologies). Support boundary (`<` ↔ `<=`), arithmetic,
  logical, negation, return-value, constant-zero/one, and statement-deletion operators with per-site
  `// mutate-ignore: <reason>` opt-outs.
- **R7 — Actionable reports & `bayan-lsp` integration:**
  Emit compact terminal diff snippets for every survivor, machine-readable `bayan-quality.json`, an
  optional self-contained `--html <path>` report, and `bayan-lsp` code-lens/diagnostic hints showing
  surviving mutants inline in the editor.

## Acceptance Criteria

1. Running `bayan test --mutate --jobs auto` works identically on Linux, macOS, and Windows (no
   `Windows has no sh` fallback).
2. On a 500-mutant unit-test suite, in-process schemata + adaptive ordering runs **≥ 10x faster**
   than process-per-mutant execution with identical kill/survive verdicts.
3. On a 1-file edit with `--changed`, only mutants in the touched functions run, completing in
   under 5 seconds on Midad-sized packages.
4. Re-running `bayan test --mutate` with no edits hits the Spec 020 cache in under 1 second.
5. Midad can retire `scripts/mutate.py` in favor of `bayan test --mutate`.
