# 029 — Tasks

Status: draft
Release: unscheduled (after spec 020 and the build-cache key task; before spec 027)
Sources: `./029-spec.md`; `./029-plan.md` (N1 decided 2026-12-03)

Plan: ./029-plan.md

Build order. Every `src/` or `runtime/` task regenerates `bootstrap/` in the same branch. Compiler source and goldens
land in separate commits.

## Gate and runtime primitives
- [ ] T1 `src/package.byn` naming the package `bayan` — files: `src/package.byn`, `scripts/bootstrap-build.sh` (only if
  `--package src` does not read it), `bootstrap/` — covers: R2, R6 (N1 gate) — done when: stage 0 and stage 1 build
  `src` with the manifest, `bootstrap-check` passes, and the bootstrap regen picks it up.
- [ ] T2 `Rt.Internal.*` builtin family gated on package `bayan` — files: `src/semantics/builtins.byn`, a new BYN
  diagnostic, a `tests/cases/diag/` case — covers: R2, R6 — done when: a call from package `bayan` type-checks, the
  same call in any other package reports the new code (diag case), and `bayan new bayan` is refused (`src/driver` new-project code; the registry refusal is T2b).
- [ ] T2b Registry refuses the package name `bayan` — files: none yet: no registry exists (package tooling is spec 023 item 22, registry hosting is the owner's); deferred until a registry publish check exists, noted in `work/todo.md` — covers: R2 (N1 gate) — done when: publishing a package named `bayan` is refused with a named error.
- [ ] T3 `Rt.Internal.cpuCount` and `createExclusive` — files: `runtime/bayan-rt.c`, `src/semantics/builtins.byn`,
  emitter lowering, `bootstrap/` — covers: R1, R2 — done when: runtime C tests cover both (POSIX + Windows branches
  compiled); `createExclusive` returns false on an existing path.
- [ ] T4 `Rt.Internal.lockFile`/`tryLockFile` with the drvfs/Windows "does not hold" answer — files:
  `runtime/bayan-rt.c`, builtins, `bootstrap/` — covers: R7 (Q4) — done when: a held lock refuses a second process,
  and an unknown `statfs` type reports not-holding.
- [ ] T5 Process-group record: fd 3 pipe, `+pid` before `setpgid` in `byn_fork_exec`, `-pid` after `waitpid`, the fork
  path taken when the record is open; the record mark (fd 3 is a FIFO and `BAYAN_TEST_RUN_ID` is set) — files: `runtime/bayan-rt.c`, `bootstrap/` — covers: R6 — done when: `run/` cases
  for timed children pass on both spawn paths, and a C test reads the expected `+`/`-` lines; a `3>file` descriptor or an unset run id gets no line and keeps the `posix_spawnp` path.
- [ ] T6 `Rt.Internal.installInterrupt` (SIGINT handler; Windows Job Object) — files: `runtime/bayan-rt.c`, builtins,
  `bootstrap/` — covers: R6 — done when: a C test sends SIGINT to a driver stand-in with nested timed children and no
  process outlives it; other programs' SIGINT behaviour is unchanged (existing `run/` cases).

## Parallel runner
- [ ] T7 Worker pool: `--test-worker`, claim counter, `result-<i>` files, source-order report; lift the refusal at
  `test.byn:268-271`; default `min(cpuCount, 8)`; help text — files: `src/driver/test.byn` — covers: R1, R2, R4,
  R10 — done when: the report of `--jobs 4` equals `--jobs 1` on a package with pass/fail/pending/timeout blocks,
  and `--changed`, `--only`, `--json` and the coverage merge match a serial run.
- [ ] T8 Watcher and progress line naming every running block — files: `src/driver/test.byn`,
  `src/driver/progress.byn` — covers: R5 — done when: nothing goes to a non-tty stderr; a tty run shows every running
  block, cut to the terminal width.
- [ ] T9 Interrupt wiring in the driver (record open, `sh` in its own process group, watcher drains to `groups` and fails the run if it stops early, handler installed; nested run keeps its outer record at fd >= 10) — files:
  `src/driver/test.byn` — covers: R6 — done when: the R6 acceptance run (sleeping blocks plus timed children, SIGINT)
  leaves no process on macOS and Linux, a SIGINT sent to `bayan test` alone leaves its caller running, and a nested `bayan test` child is ended by the outer interrupt.
- [ ] T10 Windows serial and the `--mutate` serial warning — files: `src/driver/test.byn` — covers: R3, R10 — done
  when: an explicit `--jobs 2` warns once on Windows and with `--mutate`; the default prints nothing.
- [ ] T11 `@serial because "…"` on test blocks — files: semantics attribute check, the block table, the driver, a
  `diag/` case for misuse — covers: R8 — done when: serial blocks never overlap another block (timestamps) and run
  after the pool in source order.
- [ ] T12 `Test.tempDir()`, `BAYAN_TEST_RUN_ID` (runner-owned, hidden from `Env.get`), the run lock, keep-on-fail and
  next-run cleanup, golden `{tmp}` — files: builtins, `runtime/bayan-rt.c` (`byn_env_get`), `src/driver/test.byn`,
  `src/driver/golden.byn`, `bootstrap/` — covers: R7 — done when: two blocks writing `a.txt` never collide, a failed
  block's dir survives until the next run, and a concurrent run's dirs stay.
- [ ] T13 std tests use `Test.tempDir()` — files: `lib/std/fs/fs.test.byn`, `lib/std/fs/glob.test.byn` — covers: R9 —
  done when: the std suite passes under the default `--jobs` three times in a row on wp1.
- [ ] T14 Docs: §20 and §21.2 of `docs/bayan-spec.md`, `work/tasklist.md` T6 — covers: spec *Spec changes* — done
  when: docs-check passes and each listed item is present.

## Diff on a failed `==`
- [ ] T15 `powerAssertDiff`: line diff (Myers, bounded), header with source labels, 40-line cap — files:
  `src/emitter/powerassert.byn`, `src/emitter/lowerassert.byn`, `bootstrap/` — covers: R11, R12, R16, R18 — done
  when: `run/` cases for the receipt example and a non-qualifying pair (unchanged output) pass.
- [ ] T16 Element-wise forms: lists, maps sorted by printed key, structs by field — files: `powerassert.byn` —
  covers: R13 — done when: `run/` cases show one `-`/`+` pair per changed element or field, and two map keys with equal printed forms keep left-then-right order.
- [ ] T17 Escapes, caret by display column, right-to-left fallback — files: `powerassert.byn` — covers: R14, R15 —
  done when: `run/` cases with `\r`, tab, trailing space, a wide character and Arabic text pass.
- [ ] T18 Head/tail cut over 128 KiB and the bounded cost — files: `powerassert.byn` — covers: R17 — done when: the
  two-1-MiB-strings case prints the header, the note, 40 lines and `… N more lines` (N exact) within the case time limit and under 64 MiB RSS; a pair whose ends agree prints the "difference lies in the omitted middle" note.

## Laws
- [ ] T19 enact L### parallel-report-equals-serial — done when: the owner sets `status: enacted` (drafted with `/laws
  new`).
- [ ] T20 prove L### parallel-report-equals-serial via /prove — after T7 — done when: `laws-check.js --run` holds.
- [ ] T21 enact L### diff-output-bounded — done when: the owner sets `status: enacted`.
- [ ] T22 prove L### diff-output-bounded via /prove — after T18 — done when: `laws-check.js --run` holds.
- [ ] T23 enact L### unique-test-temp-dirs — done when: the owner sets `status: enacted`.
- [ ] T24 prove L### unique-test-temp-dirs via /prove — after T12 — done when: `laws-check.js --run` holds.
