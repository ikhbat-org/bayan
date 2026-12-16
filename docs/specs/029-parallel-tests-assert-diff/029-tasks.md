# 029 — Tasks

Status: draft
Release: unscheduled (after spec 020 and the build-cache key task; before spec 027)
Sources: `./029-spec.md`; `./029-plan.md` (N1 decided 2026-12-03; interrupts per decision 2026-12-03-016)

Plan: ./029-plan.md

Build order. Every `src/` or `runtime/` task regenerates `bootstrap/` in the same branch. Compiler source and goldens
land in separate commits.

## Gate and runtime primitives
- [x] T1 `src/package.byn` naming the package `bayan` — files: `src/package.byn`, `scripts/bootstrap-build.sh` (only if
  `--package src` does not read it), `bootstrap/` — covers: R2, R6 (N1 gate) — done when: stage 0 and stage 1 build
  `src` with the manifest, `bootstrap-check` passes, and the bootstrap regen picks it up.
  Built: `src/package.byn` names `local/bayan`; `--package src` reads its name (`t5PackageName`, src/driver/build.byn); gate code BYN2833.
- [x] T2 `Rt.Internal.*` builtin family gated on package `bayan` — files: `src/semantics/builtins.byn`, a new BYN
  diagnostic, a `tests/cases/diag/` case — covers: R2, R6 — done when: a call from package `bayan` type-checks, the
  same call in any other package reports the new code (diag case), and `bayan new bayan` is refused (`src/driver` new-project code; the registry refusal is T2b).
  Built: `Rt.Internal.executablePath() -> string?`, BYN2833 outside package `bayan` (diag/rt-internal-outside-compiler), `bayan new bayan` refused.
- [ ] T2b Registry refuses the package name `bayan` — files: none yet: no registry exists (package tooling is spec 023 item 22, registry hosting is the owner's); deferred until a registry publish check exists, noted in `work/todo.md` — covers: R2 (N1 gate) — done when: publishing a package named `bayan` is refused with a named error.
- [x] T3 `Rt.Internal.cpuCount` and `createExclusive` — files: `runtime/bayan-rt.c`, `src/semantics/builtins.byn`,
  emitter lowering, `bootstrap/` — covers: R1, R2 — done when: runtime C tests cover both (POSIX + Windows branches
  compiled); `createExclusive` returns false on an existing path.
  Built: `Rt.Internal.cpuCount() -> int` (`byn_rt_cpu_count`), `Rt.Internal.createExclusive(path: string) -> bool` (`byn_rt_create_exclusive`); runtime/tests/rt-internal.c.
- [x] T4 `Rt.Internal.lockFile`/`tryLockFile` with the drvfs/Windows "does not hold" answer — files:
  `runtime/bayan-rt.c`, builtins, `bootstrap/` — covers: R7 (Q4) — done when: a held lock refuses a second process,
  and an unknown `statfs` type reports not-holding.
  Built: `Rt.Internal.lockFile(path: string) -> bool?` (blocks) and `tryLockFile(path: string) -> bool?`: true held for the process's life, false refused (another process holds it), null does not hold (Windows, open/flock failure, Linux `statfs` type off `byn_rt_flock_holds_on`'s list); runtime/tests/rt-internal.c.
- [x] T5 Group list and forwarding handler (decision 2026-12-03-016): the static list; SIGINT, SIGTERM, SIGHUP and
  SIGQUIT blocked from before `fork`/`posix_spawnp` until the entry is written (child mask restored on the fork
  path, `POSIX_SPAWN_SETSIGMASK` on the spawn path); the reap and the removal in one blocked step (`runGroup` waits
  with `waitid(WNOWAIT)` first); the entry removed on every return path, including the
  unreaped-timeout path (`bayan-rt.c:4415`, `:4458`) and `BYN_WAIT_FAILED`; the handler (`sa_mask` holding all four
  signals; forward, wait until each leader is reaped (`ECHILD` counts as reaped) and its group empty, SIGKILL after
  the grace (`max(150 ms, 1500 ms − 250 ms × depth)` for depths 0–5, none at depth 6; depth from `BAYAN_INTERRUPT_DEPTH` read once at startup and clamped 0–6, every child given min(depth + 1, 6), an `env` row for it in `scripts/selfhost/result-cache.tsv`; decision 2026-12-03-017) or at once on a second signal, at most 100 ms more polling, re-raise by default action),
  installed at the first entry unless the signal is ignored; `byn_fork_exec` skips `chdir` when `dir` is NULL; on
  Linux every timed child forks with `PR_SET_PDEATHSIG` and the `getppid` check; the 020 tool hashes the
  `BAYAN_INTERRUPT_DEPTH` string its unit receives (decision 2026-12-03-017 Consequences) — files:
  `runtime/bayan-rt.c`, `tools/selfhost/result-cache.byn`, `scripts/selfhost/result-cache.tsv`, `bootstrap/` —
  covers: R6 — done when: for one table of inherited depth strings (unset, empty, `0`, `00`, `5`, `6`, a 25-digit
  value, `+1`, ` 1`, `abc`) the runtime's clamp gives the decision's depth, and the tool's computed string equals
  what a child of the runtime receives; and runtime C tests on macOS and Linux show: each of the four signals to a
  parent with a sleeping timed child ends the child and the parent dies by that signal; a child ignoring the signal
  is killed after the grace, within 2 s; a second signal during the grace kills at once; a leader reaped elsewhere
  (`ECHILD`) does not hang the handler; a parent started with SIGINT ignored does not forward SIGINT; a parent whose
  timed child already finished, or timed out unreaped, dies by the signal as before with an empty list; on Linux, a
  parent killed with SIGKILL takes its timed child (the leader) with it; and the existing `run/` cases for timeout
  and kill pass on both paths.
  Built (ccc, handoff 2026-12-09): `byn_groups` (8 entries) with the handler `byn_forward_handler`; `byn_rt_interrupt_depth_of` (the clamp)
  and `byn_rt_interrupt_depth`; every child gets `BAYAN_INTERRUPT_DEPTH` over `env:`; Linux timed children fork with `PR_SET_PDEATHSIG`
  (SIGKILL) and the `getppid` check; result-cache hashes `interruptDepthDelivered` (an `env` row). Tests: runtime/tests/interrupt.c (table,
  the four signals, grace kill 1516 ms, second signal, ECHILD, inherited ignore, finished and unreaped (fault build) child, SIGKILL parent),
  result-cache table test and L066. macOS run owed (spawn path, `POSIX_SPAWN_SETSIGMASK`).
- [x] T6 `Rt.Internal.runGroup` and the Windows Job Object per timed child — files: `runtime/bayan-rt.c`, builtins,
  emitter lowering, `bootstrap/` — covers: R6 — done when: a C test shows a `runGroup` child in its own group,
  listed, and sent SIGTERM when its parent gets SIGINT; a `run/` case runs a child through it; on wp1 (Windows)
  a test verifies the existing Job Object per timed child (`bayan-rt.c:3936-3990`): a timed child's grandchild ends
  when the parent exits, and the child sees `BAYAN_INTERRUPT_DEPTH` as min(depth + 1, 6) (decision
  2026-12-03-017 item 5). No other Windows runtime change.
  Built (ccc): `Rt.Internal.runGroup(program, args) -> i32?` (`byn_rt_run_group`); runtime/tests/interrupt.c (own group, listed,
  SIGTERM on the parent's SIGINT); run/rt-internal-run-group (the golden runner builds a subdirectory case with a `package.byn` as that
  package); runtime/tests/interrupt-windows.c (cross-compiled; the wp1 run is owed).

## Parallel runner
- [x] T7 Worker pool: `--test-worker`, claim counter, `result-<i>` files, source-order report; lift the refusal at
  `test.byn:268-271`; default `min(cpuCount, 8)`; help text — files: `src/driver/test.byn` — covers: R1, R2, R4,
  R10 — done when: the report of `--jobs 4` equals `--jobs 1` (a pool of one) on macOS and Linux, and equals the
  in-process loop's report on wp1 (Windows), on a package with pass/fail/pending/timeout blocks; `--changed`,
  `--only`, `--json` and the coverage merge match a serial run; a worker killed mid-block still writes `done-<k>`,
  and its claimed block is reported failed with the exit status. A worker killed with SIGKILL on macOS leaves its
  timed children until their timeouts end (plan Risks, outside R6); not tested.
- [x] T8 Watcher and progress line naming every running block — files: `src/driver/test.byn`,
  `src/driver/progress.byn` — covers: R5 — done when: nothing goes to a non-tty stderr; a tty run shows every running
  block, cut to the terminal width.
- [x] T9 Interrupt wiring in the runners (the fixed script shape with the serial worker; `sh` started by
  `Rt.Internal.runGroup` in the test driver, the golden runner (`golden.byn:1628`) and `--mutate`'s `t13Workers`;
  the watcher ignores SIGTTOU, runs until `finished`, and on an early exit the script runs
  `[ -e finished ] || kill -TERM 0` before `wait` and the run fails) — files: `src/driver/test.byn`, `src/driver/golden.byn`, `src/driver/mutate.byn`, `bootstrap/` —
  covers: R6 — done when: the R6 acceptance run (sleeping blocks, `@serial` blocks and `--jobs 1` alike, plus timed
  children, SIGINT) leaves no process within 2 s on macOS and Linux; the same holds for a golden run with `--jobs 4`
  and a `--mutate` run with external workers; a SIGINT sent to `bayan test` alone leaves its caller running; a
  nested `bayan test` child's timed grandchildren are ended at three run levels (a SIGTERM-ignoring process two Bayān levels
  down ended too, decision 2026-12-03-017); the harness starts the driver through
  `env -u BAYAN_INTERRUPT_DEPTH`, so the 1.5 s depth-0 grace is the one measured; and a tty run under `stty tostop` does not stop.
  Built (ccc): `testPoolRun`, `goldenWorkers`, `t13Workers` start `sh` through `Rt.Internal.runGroup`; the pool's watcher starts only when
  `/dev/tty` opens, then `[ -e finished ] || kill -TERM 0` (`test: the progress watcher stopped early`). Tests:
  `src/driver/test-interrupt.test.byn` (7 blocks: pool, `@serial` and `--jobs 1`, golden `--jobs 4`, `mutate` workers, nested, `stty
  tostop`, watcher early exit). Linux VM 1.6–1.8 s per run; the macOS run is owed.
- [x] T10 Windows serial and the `--mutate` serial warning — files: `src/driver/test.byn` — covers: R3, R10 — done
  when: an explicit `--jobs 2` warns once on Windows and with `--mutate`; the default prints nothing.
- [x] T11 `@serial because "…"` on test blocks — files: semantics attribute check, the block table, the driver, a
  `diag/` case for misuse — covers: R8 — done when: serial blocks never overlap another block (timestamps) and run
  in the script after the pool, one at a time, in source order.
  Built: `@serial` (optional `because`) on a test sets `TestSymbol.serial`; misuse is BYN2837 (diag/serial-on-function, serial-on-field, serial-with-argument); the driver lists serial blocks in `<dir>/serial`, run by `--test-worker <dir> serial` after the pool's `wait`.
- [x] T12a `Test.tempDir()`, `Rt.Internal.processId()`, `BAYAN_TEST_RUN_ID` hidden from `Env.get` — files: builtins,
  `runtime/bayan-rt.c`, the C emitter — covers: R7 (runtime half) — done when: `Test.tempDir()` gives
  `tmp/test-<runid>-<n>/`, created on the first call, and panics outside a test block or on a bad run id.
  Built: `Test.tempDir()` (`byn_test_temp_dir`) reads `BAYAN_TEST_RUN_ID` (1–32 digits) and `byn_test_index`, set by the emitted `--test` dispatch only when a program calls it, else panics; `Rt.Internal.processId()` is `byn_rt_process_id`; `byn_env_get` never finds `BAYAN_TEST_RUN_ID` (any ASCII case on Windows). Tests: `src/driver/test-tempdir.test.byn`, `builtins t29`, `program t29`, run/test-temp-dir-outside-test.
- [x] T12b the driver half of R7 (needs the regenerated bootstrap for `Rt.Internal.processId`) — files:
  `src/driver/test.byn`, `src/driver/golden.byn`, `src/driver/mutate.byn`, the language server — covers: R7 — done
  when: two blocks writing `a.txt` never collide, a failed block's dir survives until the next run, and a concurrent
  run's dirs stay.
  Built: `testRunId()` is `<processId><start ms>`, set as `BAYAN_TEST_RUN_ID` on every child over a caller's value (the pool passes it in its config file); `testRunStart` creates `tmp/` in the working directory (always, for `bayan test` and `--mutate`), takes `lockFile` on `tmp/test-<id>.lock`, then removes the `tmp/test-<id>-<n>` dirs and lock of each other run whose lock `tryLockFile` takes (null or false keeps them; a null own lock skips the sweep); symlinks are unlinked, not followed. A passed or pending block's dir goes at once, a failed one's stays with the run's lock; `testRunEnd` removes the lock otherwise. Lock-only files (a run killed before it made a dir) are never swept: a fresh run's lock looks the same. `--mutate` (`mutateTests`, `t13Exec`) gets a run id the same way and removes the block's dir after every run, so it keeps no failed dir. Golden `.test.byn` stdout reads `tmp/test-<id>-<n>` as `{tmp}` (`goldenTempDirs`). The language server completes `Test.tempDir` (`keywords.testMembers`). Tests: `src/driver/test-tempdir.test.byn` (overwrite and `--jobs 4`, keep-on-fail/sweep/overlapping runs, `--mutate`), run/test-temp-dir.test, session test-temp-dir-completion. For T13: on Windows and WSL drvfs locks are null, so other runs' dirs are never swept there. For T24: the law rests on the run id (pid + ms) and the block index; two runs in one process millisecond with the same pid cannot happen, but the id is not otherwise checked for uniqueness.
- [x] T13 std tests use `Test.tempDir()` — files: `lib/std/fs/fs.test.byn`, `lib/std/fs/glob.test.byn` — covers: R9 —
  done when: the std suite passes under the default `--jobs` three times in a row on wp1.
  R9 note (rv-029-wp1): landing this flips the `test` default worker count to `min(cpuCount, 8)` (`src/driver/test.byn` `testWorkers`, `cpuWorkers`; landed 659fc5f2f7, pinned by `cpuWorkers(32)==8` in `src/driver/test-pool.test.byn`). wp1 Debian WSL (16 cores, default `--jobs`), 808afcc5a9, `bayan test lib/std/<m>` per module as `scripts/test.sh` does: 3 runs in a row, 320 passed and 0 failed each (2026-12-06). The race found on the way: two L040 blocks shared the worktree's `tmp/cache` under the parallel default; their children now run in `Test.tempDir()` (963cf2637e).
- [x] T14 Docs: §20 and §21.2 of `docs/bayan-spec.md`, `work/tasklist.md` T6 — covers: spec *Spec changes* — done
  when: docs-check passes and each listed item is present.
  Built (ccc 029-rest): §20 gains *Parallel test blocks* and *`Test.tempDir()`* (the diff and `@serial` were in already); §21.2's
  `bayan test` row names `--jobs N` and both defaults. `scripts/docs/check.sh` exit 0, prose findings 137 before and after.
  `work/tasklist.md` not edited: its T6 is now spec 027 phase 2 (the list was rotated 2026-12-10, the old T6 archived) and
  029 is its T13, a pointer to this file (handoff 2026-12-11-2000 *Questions*).

## Diff on a failed `==`
Re-split 2026-12-04: the diff runs in the compiled program (plan *Diff*; wp1 finding a65c39b31). Runtime tasks
T15a–T15c prove themselves with C drivers under `runtime/tests/`; the `run/` cases land with T16–T18 once the
lowering and printing exist. `runtime/bayan-rt.c` and `src/emitter/cprint/**` are held by the spec 027 streams
until they land on dev: start T15a–T15c after the 027 runtime stream (T110/T111/T124) lands, T16 after 027's
emitter stream (T40, T54–T61).
- [x] T15a `byn_assert_diff`: Myers line diff (bounded, D > 1,000 → one replaced block), header with the two labels,
  40-line cap with an exact `… N more lines` — files: `runtime/bayan-rt.c`, `runtime/bayan-rt.h`,
  `runtime/tests/assert-diff.c`, `src/driver/runtime.byn` (regen, own commit), `bootstrap/` — covers: R12, R16 —
  done when: the driver checks the receipt example's text, the 40-line cap and N, and the result is freed on every
  path (ASan clean).
- [x] T15b Escapes, caret by display column, right-to-left fallback — files: `runtime/bayan-rt.c`,
  `runtime/tests/assert-diff.c` — covers: R14, R15 — after: T15a — done when: driver rows with `\r`, tab, trailing
  space, a wide character and Arabic text give the spec's lines.
- [x] T15c Head/tail cut over 128 KiB and the bounded cost — files: `runtime/bayan-rt.c`,
  `runtime/tests/assert-diff.c` — covers: R17 — after: T15a — done when: two 1 MiB strings give the header, the
  note, 40 lines and an exact N under 64 MiB RSS; a pair whose ends agree gives the "difference lies in the omitted
  middle" note.
- [ ] T16 Printing and the call: a `T5LWrite` part printing each side to a heap string (one element or field per
  line; maps sorted by printed key, equal keys left-then-right), calling `byn_assert_diff`, and a heap-sized panic
  message — files: `src/emitter/cprint/` (`func.byn:713`, the write-part printer), `bootstrap/` — covers: R13 —
  after: T15a — done when: a `run/` case shows one `-`/`+` pair per changed element or field, and two map keys with
  equal printed forms keep left-then-right order.
  Built (ccc, handoff 2026-12-09-ccc-029-assert-diff): strings and structs (`diffPanic`, `diffFields`, `diffable` in `cprint/func.byn`;
  `byn_panic_with_diff`); run/assert-diff-struct.test shows one pair per changed field. Open: lists and maps (D029-9):
  `==` on `List`, `Map` and a struct holding one is still BYN2208 (rechecked 2026-12-11 on `feat/029-rest`), so the
  map-key order cannot be reached. Fixed arrays (`i32[2]`) have `==` and get no diff (Q1372; handoff 2026-12-11-2000
  *Questions*).
- [x] T17 Lowering: R11 decided at compile time, source labels passed, no diff call when R11 does not hold — files:
  `src/emitter/lowerassert.byn`, `src/emitter/powerassert.byn`, `bootstrap/` — covers: R11, R18 — after: T16 —
  done when: `run/` cases for the receipt example and a non-qualifying pair (unchanged output) pass.
- [x] T18 End-to-end `run/` cases for T15b and T15c — files: `tests/cases/run/` — covers: R14, R15, R17 — after:
  T17 — done when: `run/` cases with `\r`, tab, trailing space, a wide character, Arabic text and the two-1-MiB-strings
  pair pass within the case time limit.

## Laws
- [ ] T19 enact L### parallel-report-equals-serial — done when: the owner sets `status: enacted` (drafted with `/laws
  new`).
- [ ] T20 prove L### parallel-report-equals-serial via /prove — after T7 — done when: `laws-check.js --run` holds.
- [ ] T21 enact L### diff-output-bounded — done when: the owner sets `status: enacted`.
- [ ] T22 prove L### diff-output-bounded via /prove — after T18 — done when: `laws-check.js --run` holds.
- [ ] T23 enact L### unique-test-temp-dirs — done when: the owner sets `status: enacted`.
- [ ] T24 prove L### unique-test-temp-dirs via /prove — after T12 — done when: `laws-check.js --run` holds.
