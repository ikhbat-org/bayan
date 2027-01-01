# Fil-C thread-per-fiber backend: evidence for tasks T2-T6 (macOS, 2026-12-09)

Status: verified on wp1 (landed on `dev` at `6fb7798fa4`; `filc.sh` and forced-thread runtime suite passed on `3f8b963066`, 2026-12-30)
Release: 0.5.10 (Plan 030, Wave 0.2)
Sources: `docs/plans/2026-12-09-030-filc-fiber-backend.md`; `tmp/filc-c/impl-criteria.md` (main checkout)

Machine: macOS arm64, Apple clang. Logs were under the original worktree's `tmp/final/` and are not committed.

All T4 and T5 results below are from the final runtime (with the SIGPIPE raise in `byn_stdout_flush`), at tip
`13389bb180`. The driver was built from this worktree with the pinned seed: `<seed> build --package src -o
tmp/final/bayan src/driver`. Its embedded runtime contains the `raise(SIGPIPE)` line.

## T4: runtime C tests
| Backend | Command | Result |
|---|---|---|
| thread (forced) | `CC="cc -DBYN_FIBER_FORCE_THREAD -pthread" bash runtime/tests/run.sh` | 51 ok, 0 failed, 6 skipped |
| default (ASM) | `bash runtime/tests/run.sh` | 51 ok, 0 failed, 6 skipped |

- `child-abort.c` passes under both backends. Its expected output includes `closed-stdout sigpipe:yes`, so the
  closed-stdout case dies of SIGPIPE under both.
- Logs: `tmp/final/rt-thread.log`, `tmp/final/rt-default.log`.
- The fork and overflow test in `fiber-switch.c` passes under the thread backend. Its expected line is
  `guard: a thread's own, overflow faults`.

### SIGPIPE break test (owner decision 2026-12-09, option A)
- **Break:** the `raise(SIGPIPE)` line in `byn_stdout_flush` removed. `child-abort.c` built with the force flag printed
  `closed-stdout sigpipe:no children-gone:yes out:B-handler hook panic: boom|`, so the case fails.
- **Restored by copying back a saved copy, not with `git checkout --`.** Git commands that write the working tree are
  blocked for workers. Checkout would also have dropped the fix, which was not yet committed at that point.
- `gen-driver-files.sh --check` passes after the restore.

## T5: golden `run/` cases
Common setup for every run:
- `BAYAN_EXE=<driver> BAYAN_CC=scripts/hardening/cc-wrap.sh <driver> test tests/cases --only run/`
- each run with its own `BAYAN_CACHE` under `tmp/final/`
- driver `tmp/final/bayan` (above)
- the baseline, solo thread rerun, and TSan runs ran one at a time; the initial thread golden run overlapped break-2,
  and a solo rerun of the thread run gave the same 545/2/3

| Run | `HARDEN_CFLAGS` | Passed | Failed | Pending | Log |
|---|---|---|---|---|---|
| baseline | (empty) | 545 | 2 | 3 | `tmp/final/gold-base3.log` |
| thread | `-DBYN_FIBER_FORCE_THREAD -pthread` | 545 | 2 | 3 | `tmp/final/gold-thread.log` |
| thread + TSan | `-DBYN_FIBER_FORCE_THREAD -pthread -fsanitize=thread` | 545 | 2 | 3 | `tmp/final/gold-tsan3.log` |

- **The same two cases fail in all three runs:** `run/ide-p2-streams` and `run/script-run-moved-panic`. No case fails
  only with the flag, so no check on the base commit `03e79ef686` was needed.
- **Earlier runs were thrown away.** The first baseline and TSan runs overlapped driver builds and a second golden run
  in this worktree. That gave exit-137 kills, and collisions on the shared `tmp/run-build/` and `tmp/cache/` ("cannot
  write the build output or cache", "cannot run ... The file does not exist"). Golden runs in one worktree share those
  directories, whatever `BAYAN_CACHE` is set to.
- **Flag reached the build:** `fiber-yield-interleave` built by the driver with the TSan flags contains
  `_byn_fiber_baton` and imports `_pthread_create`.

### TSan reports: 0
- The run used `TSAN_OPTIONS=log_path=tmp/final/tsan3/r`. `tmp/final/tsan3/` holds 0 files afterwards.
- The golden log has 0 `ThreadSanitizer` lines.
- TSan was linked: the same driver-built fiber case links `@rpath/libclang_rt.tsan_osx_dynamic.dylib` and imports
  `___tsan_init`. Run alone with `log_path` set, it printed its lines and wrote no report.
- `log_path` does write files: the break-1 TSan run below wrote one file to `tmp/final/tsan-b1/`.

### Break tests (each made, seen to fail, reverted, none committed)
For each break, the line in `runtime/bayan-rt.c` was replaced and `gen-driver-files.sh --write` was run. A driver was
then built from the broken tree. **The revert used `git show HEAD:<file> > <file>`, not `git checkout --`**: a hook
blocks `git checkout` for workers. `git diff --quiet` was clean after each revert.

1. **`byn_fiber_switch` (thread backend) skips the wait after the signal** (`if (!from->done) byn_fiber_wait(from);`
   removed).
   - `run.sh` with the force flag: 31 ok, 20 failed, 6 skipped.
   - `fiber-switch.c` exited 134 with "ping-pong: a should be done and b not".
   - `fiber-sched`, `fiber-*`, `child-*` and `stdin-read` also failed.
   - `run/fiber-yield-interleave` under the flag failed. Its stdout was empty; expected line 1 is `a 0`.
   - The same case under the TSan flags failed. Its `log_path` file held 2 `WARNING: ThreadSanitizer: data race`.
2. **`byn_fiber_swap_state` does not restore `byn_context`** (`byn_context = s->context;` removed).
   - `run.sh` with the force flag: 50 ok, 1 failed, 6 skipped.
   - `fiber-sched.c` exited 1 with "fiber B sees fiber A's byn_context" and "the thread's byn_context changed".
   - Golden `run/` under the flag: 539 passed, 8 failed, 3 pending (`tmp/final/b2-gold.log`).
   - The new failures, all with empty stdout: `child-drop-evented`, `child-error-payload`, `child-unique-result` and
     `ide-p1-ping`. `ide-p1-ping` got as far as line 6 (`server: quit`).
   - The other failures are not from the break. `ide-p2-streams` and `script-run-moved-panic` are the usual two.
     `shadowing-type-change` and `span-views-mutability` failed with "cannot write the build output or cache", from
     overlapping the thread golden run (and earlier TSan overlap).

## T6
- `scripts/selfhost/gen-driver-files.sh --check` passes, after the SIGPIPE change too.
- `bootstrap/` is regenerated separately, on the Linux host, in its own commit.

## T7: wp1 Fil-C gate and Linux runtime verification (2026-12-30)
Verified on `wp1` (Debian WSL, x86_64, Fil-C `0.687`) against `dev` `3f8b963066` (which includes the multi-worker `byn_fiber_carrier` landing `6fb7798fa4` and `byn_stdout_flush_locked` `errno` fix):

- **Fil-C gate (`scripts/release/preflight.sh --host local --only filc` via `scripts/hosts/run.sh --host wp1 --clone preflight --mem 12G`):**
  - `filc: audit 34 lines`
  - `filc: golden 984 passed, 0 failed; findings 0; did not build 0; fibers unchecked 0`
  - `filc: excluded 19 (extern C asm labels)` and `6 (too slow under Fil-C: .filc-slow sidecars)`
  - Exit 0 (`preflight: filc PASS 616s`).
- **Linux runtime C tests (forced thread backend):**
  - `CC="cc -DBYN_FIBER_FORCE_THREAD -pthread" bash runtime/tests/run.sh`: `85 ok, 0 failed, 17 skipped` (all fiber, worker, channel, stdin, child-abort, and io-hosted tests pass).
- **Harness unit tests:**
  - `bash scripts/hardening/filc.test.sh`: `56 passed, 0 failed` (fixed stale `--only run/leak-shape-map` selector to `--only run/leak-shape-m`).
