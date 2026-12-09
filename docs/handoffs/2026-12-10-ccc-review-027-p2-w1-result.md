# Result (ccc): independent review of 027-p2-w1 (`7729a9ed9a..ea80a1857d`)

Brief: `docs/handoffs/2026-12-10-ccc-review-027-p2-w1.md`. Reviewed handoff: `docs/handoffs/2026-12-08-ccc-027-p2-w1-workers.md`.
Linux x64, gcc 13.3, glibc 2.39. `docs/lessons/for-ai.md`, which the brief names, does not exist in this checkout (no
`for-ai*` file anywhere in the repo), so it was not read.

## Findings

Severity: HIGH = wrong behavior or a crash once two workers run; MEDIUM = a defect with a narrower trigger, or a
disposition the accepted inventory promises that the code lacks; LOW = small, latent or cosmetic (each in
`work/todo.md`). Line numbers are at this branch's HEAD.

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| HIGH | `runtime/bayan-rt.c` `byn_child_pipe_write` (now ~8466), `byn_io_run_with` (~4910) | Around each write to a child's stdin, SIGPIPE's **process-wide** disposition is saved, set to SIG_IGN and restored. Two workers doing this at once race: one restores SIG_DFL while the other writes, or one saves the other's SIG_IGN and puts it back. T206's inventory lists variables only and missed this process-wide state. | Workers 0 and 1 each write to a child that has closed its stdin: the process dies of SIGPIPE (exit 141), or SIGPIPE stays ignored for the rest of the run. | ran: probe, then `runtime/tests/sigpipe-threads.c` against the pre-fix runtime: 5 of 5 runs failed (one exit 141, four `sigpipe:changed`) | 791d53e6a (source), 2c5e50a45 (test), c1aacfcd9 (regen) |
| MEDIUM | `runtime/bayan-rt.c` ownership checker (`byn_own_*`, ~237–350, `BYN_DEBUG`) | T206's inventory (accepted by the main session) says the debug ownership table "gets a runtime lock (T207 adds it with the worker lock helpers)". T207 did not add it. | Debug builds whose fibers claim or drop owned storage on several workers: a table grown by one worker is freed while another reads it. The probe saw heap corruption, a false "second owner" panic and segfaults. Not reachable from a program yet (workers are reachable only from C tests in this wave). | ran: `runtime/tests/own-threads.c` against the pre-fix runtime failed 5 of 5 runs (4 × exit 139, 1 × `munmap_chunk(): invalid pointer`) | b1bbc7a39 (source), 2c5e50a45 (test), c1aacfcd9 (regen) |
| MEDIUM | `src/driver/cc.byn:235`, `src/driver/cache.byn:720` (and `runtime/tests/run.sh`'s `-lm -ldl`) | The runtime now calls `pthread_create`/`pthread_join` from every program, but the native link line passes only `-lm`, never `-pthread`. Before glibc 2.34 those symbols live in `libpthread`, not `libc`. | `bayan build`/`run` with the system `cc` on a glibc < 2.34 host (Debian 11, Ubuntu 20.04, RHEL 8) fails to link **every** program, workers or not. zig's linux targets are musl, so they are not affected. | read + `objdump -T libc.so.6` here: `pthread_create` and `pthread_join` have default version `GLIBC_2.34` (they moved into libc then). Not run: no older glibc here (no docker, no zig). | **not fixed**: it is a `src/driver` change (the wave rule says no `src/`; `cc-t29.test.byn` expects the current flags) or an owner decision on the minimum glibc (open point 1) |
| LOW | `runtime/bayan-rt.c:6912` | `byn_worker_waits`: while any worker of its sets has started, even an idle one, worker 0 with a parked fiber waits for its inbox forever, so a real deadlock hangs instead of getting the R12 report. | A fiber on worker 0 receives from a channel nobody will send to, and worker 1 is idle. | read | todo |
| LOW | `runtime/bayan-rt.c:7127` | Under `Io.Simulated`, the inbox wait calls the virtual clock's `wait(INT64_MAX)`, which returns at once, so worker 0 busy-spins. | A simulated scheduler on worker 0 with another worker started. | read | todo |
| LOW | `runtime/bayan-rt.c:7947` | `byn_child_fatal_on` exchanges `done` before it installs the handlers (the inventory says "under the child-table lock"). | A second worker's first child starts before the fatal-signal handlers exist, so a SIGTERM in that window is not forwarded. | read | todo |
| LOW | `runtime/bayan-rt.c:6731` | `byn_worker_free` frees leftover CANCEL_CELL messages without dropping their shared handle. | That cancel cell is never freed. | read | todo |
| LOW | `runtime/bayan-rt.c:9381` | `c->handles` is read plainly while other threads change it atomically. | A data race report under TSan. | read | todo |
| LOW | `runtime/bayan-rt.c:9369` | `posted[8]` | A cell with scopes on more than 8 other workers posts duplicate messages (extra work only). | read | todo |
| LOW | `runtime/bayan-rt.c:6944` | Worker 0's record and wake pipe are never freed or pooled. | One record and one pipe leak per thread that starts a set. | read | todo |
| LOW | `runtime/bayan-rt.c:6861` | A SPAWN message drained on worker 0 inside a nested `provide io:` creates the fiber on the inner scheduler. | Unreachable until another worker places fibers on worker 0. | read | todo |
| LOW | `runtime/bayan-rt.c:6122` | `sigprocmask` in a threaded process is unspecified by POSIX. | None on Linux or macOS (per thread there); `pthread_sigmask` says what is meant. | read | todo |
| LOW | `runtime/bayan-rt.c:6515` | `byn_nt_query`: the inventory says "atomic (T207)", but it is still a plain static. | None in practice (Windows only, idempotent pointer store). | read | todo |
| LOW | `runtime/bayan-rt.c:2873` and others | Raw `__atomic_*` builtins sit in code every platform compiles, beside `_MSC_VER` branches. | None: the runtime already needs GCC/Clang builtins (`__builtin_mul_overflow`), so MSVC never built it. Shown not to be a build break; style only. | read | todo |
| LOW | `runtime/bayan-rt.c:309` | `byn_own_insert`'s out-of-memory panic runs under `byn_own_lock`, which this review added. This is P2W1-8's situation. | A handler that then touches ownership would deadlock (handlers cannot allocate). | read | todo |
| LOW | `docs/specs/027-concurrency/027-tasks.md:736` | T214 is ticked, but its done-when "atomic coverage … counters" is still open (P2W1-1, emitter side). | Only bookkeeping. | read | todo |

Candidate findings I tested and dropped:
- A panic caught per test that leaves `byn_aborting` set: each test runs in its own process (`--test N`, `src/emitter/cprint/program.byn:250`).
- A handler that suspends while a second fiber on the same worker panics, so `pause()` blocks the first: spec §7.6 forbids `suspend` in handler bodies.
- `byn_cancel_cell.canceled` changed from `bool` to `int64_t` under emitted code: the emitter only calls the accessors (`src/emitter/cprint/channel.byn`, `builtin.byn:482`).
- MSVC builds broken by the raw builtins: see the LOW above.
- `byn_kill_all_children` losing the old per-child kill: same signal, same pids.
- A channel sender or stdin waiter that a settle and a cancel both reach: the park numbers and the lock order hold. I walked both orders and both drain orders. `channel-threads.c`'s race rounds cover this.

## Tasks against their done-when (handoff ticks)
- T206–T209, T211–T213, T215, T216, T267, T293: met as written. T216's `run/panic-two-workers` is T223's, and `panic-workers.c` stands in for it, as the handoff says. T212's "(worker, id)" is met through P2W1-7's equivalent: the pointer is touched only under the lock while linked, and the wake goes by id.
- T207: met for the four names. But T206's inventory (the T207 inventory line) also promised the `byn_own_table` lock (fixed here) and an atomic `byn_nt_query` (LOW).
- T214: partly met. The coverage counters are open (P2W1-1); see the LOW and open point 3.
- Questions P2W1-1..9: each option taken is the conservative one, or the one the plan names. P2W1-4 (Windows panics beyond worker 0) and P2W1-9 (workers block every signal) are the safe choices. P2W1-9 is also why worker threads are immune to the SIGPIPE race above, while worker 0 is not.

## Test runs (this machine, after the fixes)
- `bash runtime/tests/run.sh`: 50 ok, 0 failed, 16 skipped (before the fixes: 48 ok, 0 failed, 16 skipped).
- `bayan test tests/cases --only 'run/'` with a driver built from `bootstrap/bayan.c`, then `src/driver` rebuilt with it (so the regenerated runtime is embedded): 546 passed, 1 failed, 3 pending. The failure is `run/child-drop-evented`, the known flake (two children race to print; see the reviewed handoff). It then passed 5 of 5 runs alone.
- ASan+UBSan with leak checks, and TSan (`tmp/san.sh`, not committed): `sigpipe-threads`, `own-threads` and `child-io` 3 runs each, 0 failures. Each of the wave's nine tests 1 run each under both, 0 failures.
- `scripts/selfhost/gen-driver-files.sh --check`: passes. `scripts/ci/libc-inventory-check.sh`: only the 8 Windows names the reviewed handoff already lists. This review's `sigismember`, `sigpending` and `sigwait` were added to `runtime/libc-uses.txt`.
- Not run: Windows, macOS, the full `scripts/test.sh`, mutation runs. `bootstrap/bayan-rt.{c,h}` were not regenerated (land.sh does that).

## Break-checks
Each new test was built against the pre-fix runtime (`git show 6e5afe302:runtime/bayan-rt.c`) and run 5 times:
- `sigpipe-threads.c`: 5/5 failed: one `exit 141` (killed by SIGPIPE), four `two-writers closed:1 sigpipe:changed pending:no`.
- `own-threads.c`: 5/5 failed: four `exit 139` (segfault), one `munmap_chunk(): invalid pointer` (abort).
With the fixes, both pass every run: 3 plain runs, 3 ASan and 3 TSan each, and once in `run.sh`.

## Open points for the owner
1. **Minimum glibc and `-pthread`** (MEDIUM above, not fixed). Options:
   - (a) The driver adds `-pthread` to the native link on non-Windows hosts (`cc.byn`, `cache.byn`, the `cc-t29` expectations, `run.sh`). This is a `src/` change for whichever wave owns the driver.
   - (b) Declare glibc ≥ 2.34 the minimum for native `cc` builds.
   - (c) Load the thread calls lazily.

   (a) is the conservative pick. It needs a question number in `docs/bayan-questions.md`; none was allocated here, to avoid a clash with other sessions.
2. The handoff's SIGPIPE comment said "no other fiber runs with it ignored". With the fix, SIGPIPE is held off per thread, and a SIGPIPE sent to the process with `kill` during that write is taken off, as SIG_IGN dropped it before. Behavior for a program on one worker is unchanged (`child-io.c` passes, including its `sigpipe:default pending:no` line).
3. T214 is ticked with P2W1-1 open. Either untick it, or add a compiler-side task for atomic `byn_cov[]` adds before `.compute` children run covered code.
4. `docs/lessons/for-ai.md`, which the brief names, does not exist.
