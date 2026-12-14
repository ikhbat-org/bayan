# 036 — Per-program memory ceiling

Status: approved (owner 2026-12-14, `work/todo.md` "NOW ... per-program memory ceiling"; design: Neon, neon-think2
`maxmem-config`)
Release: unscheduled (aimed at 0.5.6)
Sources: owner decision 2026-12-14 (`work/todo.md`); Neon (neon-think2, `maxmem-config`); Q1388.
Builds on: plan 033 (`docs/plans/2026-12-13-033-memory-ceiling.md`, the `BAYAN_MAX_MEMORY` ceiling, on `dev`)

## Context

Plan 033 gave every program a 4 GiB ceiling, changed only through the env var `BAYAN_MAX_MEMORY`. A shipped program
(an editor, a database) cannot carry its own limit, the compiler gets the same 4 GiB as a test, and children inherit
whatever the parent's environment held.

## The rule (spec §9.9, replaces the "The ceiling is the environment variable" sentence)

Precedence, highest first:
1. `Memory.setLimit(bytes)` called by the program (any time; `0` = no limit).
2. `BAYAN_MAX_MEMORY` in the environment (raises or lowers; same syntax as today).
3. `memoryLimit: "<size>"` in the program's `package.byn`, built into the binary (same size syntax, `"0"` = no limit).
4. 4 GiB.

The panic text names where the limit came from: `(set BAYAN_MAX_MEMORY, e.g. 16G, or 0 for no limit)` stays for
cases 2–4; for case 1 it reads `(set by Memory.setLimit)`.

## Changes by area

1. **Manifest** (`src/semantics/manifest.byn`): new optional field `memoryLimit`, a string in the env syntax, checked at
   compile time. Malformed value → error (next free code in the manifest's BYN31xx range, wording like
   `` `memoryLimit` must be a size such as "512M", "16G" or "0" ``). In a `kind: .lib` package → error like BYN3102
   (`workers`): a library never chooses the ceiling. Add to the known-fields list. Unit tests in
   `src/semantics/manifest-t29.test.byn`; `tests/cases/manifest/` cases for valid, malformed, in-lib.
2. **Emitter** (`src/emitter/cprint/program.byn`, and `fiber.byn` if it emits the same prelude): emit the baked value
   the way `workersCompute` reaches C, as a constant the runtime reads (`-1` when absent).
3. **Runtime** (`runtime/bayan-rt.c` and its mirror in `src/driver/runtime.byn`, kept identical):
   `byn_mem_limit_now` resolves env → baked → 4 GiB; add `byn_mem_set_limit(int64_t)` (atomic store, `0` = off,
   negative = panic "not a size") and a flag so the panic text names `Memory.setLimit`. Runtime C test in
   `runtime/tests/memory-limit.c`.
4. **Std API**: `Memory.setLimit(i64 bytes)` (and `Memory.limit() -> i64` to read the current value, `0` = none),
   placed where other runtime-backed std calls live (follow the existing pattern for a C runtime call; check
   `docs/bayan-library-tiers.md` for tier). `run/` cases: setLimit lowers and trips; setLimit(0) turns it off; the
   baked `memoryLimit` trips; env beats baked.
5. **Compiler and test runner**: `src/package.byn` gets `memoryLimit: "16G"`. The test runner (`bayan test`, golden
   runner) gives each test process `BAYAN_MAX_MEMORY=2G` unless the case or the test's package sets its own (a case
   `.env` wins). `bayan` does not pass an inherited `BAYAN_MAX_MEMORY` to children it spawns for its own work (C
   compiler, test processes); `bayan run <prog>` keeps passing it, since the user started that program.
6. **Docs**: spec §9.9, `docs/memory-leaks.md` "Process ceiling", `CHANGELOG.md` Unreleased, manifest field in the
   spec's `package.byn` section, diagnostics pages via the generator.
7. **Bootstrap**: regenerate `bootstrap/` in its own commit (compiler source and goldens in separate commits too).

## Verification

- Touched selectors only on mb1 is not allowed (memory rule): all runs on wp1 under `MemoryMax`.
- `bayan test tests/cases --only 'manifest/'`, `--only 'run/memory-limit'`, `runtime/tests/run.sh`, the
  `bound: memory-ceiling` test in `src/driver/bounds.byn`; then the full suite on wp1 (12G, `--jobs 8`).
- Break-test: drop the baked branch in `byn_mem_limit_now` → the baked run/ case fails; drop the lib check → the
  in-lib case fails.

## Out of scope

`--mode fast` defaulting to no limit (after 0.6, when string leaks are fixed); per-target sections (`package.byn` is
one program per package today).
