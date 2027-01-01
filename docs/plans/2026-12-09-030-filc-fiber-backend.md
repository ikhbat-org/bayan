# Plan 030: a Fil-C fiber backend, one OS thread per fiber (option c)

Status: done
Release: 0.5.10 (landed on `dev` `6fb7798fa4`; `wp1` Fil-C gate verified 2026-12-30 with 0 findings; fallback skip list retired)
Branch: off `feat/027-effects` (fibers live there, not on `dev`)
Sources: owner decision, option (c) with fallback (d)(iii) (`tmp/filc-c/criteria.md` item 1); decision 020
(`docs/decisions/2026-12-05-020-filc-release-gate.md`); `runtime/bayan-rt.c` "Fibers" section (`:4949`);
`scripts/hardening/filc.sh`; `scripts/hardening/versions.env`.

## Owner decision

- **Option (c).** Add a Fil-C fiber backend to `runtime/bayan-rt.c`. Each fiber runs on its own OS thread (pthread).
  A handoff lets exactly one fiber run at a time.
- **Timebox.** 2 days, before the 0.5.0 cut.
- **Fallback (d)(iii).** If the timebox runs out, the Fil-C gate keeps a skip list of the fiber cases. That skip list
  expires at 0.6.0.

## Why

Decision 020 says every release runs the golden `run/` cases under Fil-C and waits for 0 findings. Fil-C rejects inline
asm and has no ucontext. So under `__FILC__` the runtime picks the stub backend (`bayan-rt.c:4955-4958`), and every
case that creates a fiber panics with "fibers are not supported on this target" (`:5296-5305`). The fiber code is then
never checked by Fil-C.

## Today (what the code does)

### Backend selection, `runtime/bayan-rt.c`

| Branch | Chosen when | Where |
|---|---|---|
| `BYN_FIBER_WINDOWS` | `_WIN32` | `:4953-4954` |
| `BYN_FIBER_ASM` | x86-64 or AArch64, not `__FILC__` | `:4955-4963` |
| stub (no macro) | everything else, so wasm32 and Fil-C | `:5118-5126`, `:5294-5316` |

### What each backend implements

| Function | Windows | ASM | Stub |
|---|---|---|---|
| `struct byn_fiber` | `:5000-5008` | `:5019-5027` | `:5120-5124` |
| `byn_fiber_create` | `:5185` | `:5248` | `:5296` (panics) |
| `byn_fiber_switch` | `:5213` | `:5275` | `:5302` (panics) |
| `byn_fiber_destroy` | `:5222` | `:5284` | `:5307` (no-op) |
| `byn_fiber_guard` | `:5234` (NULL) | `:5290` | `:5311` (NULL) |
| entry function | `byn_fiber_main` `:5176` | `byn_fiber_start` `:5241` | none |
| stack cache | `:5012-5013` | `:5029-5030` | none |

The ASM backend also has `byn_fiber_swap` / `byn_fiber_entry` in assembly (`:5035-5107`) and `byn_fiber_page`
(`:5109`). The public contract is in `runtime/bayan-rt.h:684-711`.

### Shared by all backends

- `byn_fiber_saved` (`:4967-4975`): the panic in flight, `panic_handlers`, and `context` (the allocator).
- `BYN_FIBER_SCHED_FIELDS` (`:4980-4996`): what the scheduler keeps in each fiber (queue link, timer, park place,
  cancel target, scope, shield, channel wait, `sched`, deadlock-panic site, live list links).
- `byn_fiber_thread` and `byn_fiber_now` (`:5129-5130`), `byn_fiber_self` (`:5132`).
- `byn_fiber_swap_state` (`:5137-5154`): saves the per-fiber items into `from`, loads them from `to`. Every switch
  calls it right before it moves.
- `byn_fiber_return` (`:5156`), `byn_fiber_done` (`:5162`), `byn_fiber_cache_count` (`:5166`).

### How the rest of the runtime calls the backend

Only three backend functions are called from outside the section, at eight places:

| Call | Where | Purpose |
|---|---|---|
| `byn_fiber_create` | `:5586` (`byn_sched_spawn`) | every spawned fiber |
| `byn_fiber_create` | `:6502` (`byn_io_provide_enter`) | the home fiber of a `provide io:` scheduler |
| `byn_fiber_switch` | `:5657` (`byn_sched_park_on`) | a fiber parks, back to the scheduler home |
| `byn_fiber_switch` | `:5966`, `:6289` (`byn_sched_child_wait_until`, POSIX and Windows) | shielded child wait |
| `byn_fiber_switch` | `:6396` (`byn_sched_loop`) | the scheduler runs the next ready fiber |
| `byn_fiber_destroy` | `:6399` (`byn_sched_loop`) | a fiber that is done |
| `byn_fiber_destroy` | `:6522` (`byn_io_provide_exit`) | the `provide io:` home, which is never done |

Everything else goes through `byn_sched_park_on` (`:5650`) and `byn_sched_push` (`:5422`):

- **Scheduler.** `byn_sched_loop` (`:6375`) pops a ready fiber, sets its `creator` to the home (`:6395`), switches to
  it, and destroys it when done. `byn_sched_run_io` (`:6442`) makes the calling thread the home.
- **Timers.** `byn_sched_sleep` (`:5674`) pushes onto the heap and parks. `byn_sched_fire` (`:6341`) pushes due fibers.
- **Event loop.** `byn_loop_wait_fds` / `byn_sched_wait_child` park (`:5863`, `:5916`); `byn_loop_poll` (`:5797`)
  pushes ready fibers (`:5812`). It runs on the home fiber.
- **Channels.** `byn_channel_park` (`:8523`, parks at `:8527`); send, receive and the drops push the peer (`:8544`,
  `:8582`, `:8594`, `:8612`).
- **Cancel.** `byn_fiber_cancel` (`:8069`) sets `f->cancel` and unparks `f` (push at `:8064`). No switch.
- **Scopes.** `byn_scope_park` (`:8078`); `byn_scope_child_main` (`:8083`) pushes the owner (`:8100`, `:8102`);
  `byn_scope_spawn` (`:8122`) spawns at `:8133` and parks inline under Io.Blocking (`:8142`).
- **Shield.** `byn_shield_enter` / `byn_shield_exit` (`:8349`, `:8372`) and `byn_shield_drop_all` (`:8391`) read
  `byn_fiber_self()` only. No switch.
- **Stdin.** `byn_stdin_acquire` parks (`:7701`); `byn_stdin_release` pushes (`:7718`).

So a new backend needs `create`, `switch`, `destroy`, `guard` and a struct. Nothing above the backend changes its
logic.

## Design

### Selection

Add a `BYN_FIBER_THREAD` branch between Windows and ASM at `:4953-4963`. It is chosen when `__FILC__` is defined, or
when `BYN_FIBER_FORCE_THREAD` is defined (for testing on plain clang). Windows is checked first, so Windows is
untouched. Without either macro, x86-64 and AArch64 still get `BYN_FIBER_ASM`. wasm32 keeps the stub. Fix the comment
at `:4956-4957`.

### Handoff

- One process-wide mutex (the baton lock).
- Each fiber has one condition variable and a `run` flag. The flag means "it is your turn".
- `byn_fiber_switch(to)` keeps the first four lines every backend has (`:5276-5280`): same-fiber check, done check,
  `byn_fiber_swap_state`, set `byn_fiber_now`. Then, in place of `byn_fiber_swap`: lock; set `to->run`; signal `to`;
  clear `from->run`; wait on `from`'s condition in a loop until `from->run` is set; unlock.
- The flag is read and written only under the lock, and the wait is a loop. So a signal sent before the wait is not
  lost, and a spurious wake does nothing.
- Running code never holds the lock. The lock is held only inside the handoff. No panic is raised while it is held.
- The thread itself (`byn_fiber_thread`) needs a condition variable too. Set it up on the first `byn_fiber_create`, as
  the Windows branch does for its handle (`:5186-5189`).

### Create, exit, destroy, join

- **Struct.** `creator`, `fn`, `arg`, `done`, the pthread handle, the condition variable, `run`, `dead`,
  `BYN_FIBER_SCHED_FIELDS`. Allocated with `calloc`, fields set as the Windows branch does (`:5200-5209`).
- **Create.** Start the thread at once. Its entry waits for its first turn. A failed `pthread_create` is a panic with
  its own text.
- **Exit.** When `fn` returns the entry sets `done` and hands off to the creator without waiting, then the thread
  function returns. This is `byn_fiber_return` (`:5156`) with the wait skipped when `from->done`.
- **Destroy of a done fiber** (`:6399`): `pthread_join`, destroy the condition, free.
- **Destroy of a fiber that is not done** (`:6522`, the `provide io:` home, and a fiber never switched to): set `dead`,
  set `run`, signal, join, free. The woken thread sees `dead` and leaves with `pthread_exit`. It touches nothing shared
  on the way out. Its stack is dropped with no unwinding, as the ASM backend drops a stack today.
- **No cache.** `byn_fiber_cache_count` returns 0 (the `#if` at `:5167` already does this). `byn_fiber_guard` returns
  NULL, as on Windows.

### Stack size

`pthread_attr_setstacksize` with `BYN_FIBER_STACK` (1 MiB, `:4951`), so a fiber's depth limit matches the ASM backend.
The pthread default guard page stays. Fil-C frames may be larger than native ones; see Risks.

### Thread-local state

Today these assume one OS thread runs every fiber. With a thread per fiber, each fiber thread would see its own zeroed
copy. For example `byn_sched_home` would be NULL on a fiber thread and `byn_sched_check` (`:5562`) would panic.

| Variable | Where | Problem with many threads |
|---|---|---|
| `byn_panicking`, `byn_panic_text`, `byn_panic_now`, `byn_panic_file`, `byn_panic_line` | `:78-82` | `byn_fiber_swap_state` would load `to`'s panic into `from`'s thread |
| `byn_panic_handlers` | `:83`, `bayan-rt.h:100` | same; a wrong chain means a `longjmp` (`:135`) onto another thread's stack |
| `byn_fiber_thread`, `byn_fiber_now` | `:5129-5130` | each thread would have its own root fiber; `to == &byn_fiber_thread` (`:5280`) would be wrong |
| `byn_sched_outermost`, `byn_sched_current` | `:5348-5349` | a fiber thread would see an empty scheduler |
| `byn_sched_seeded`, `byn_sched_rng` | `:5434-5435` | the seed would restart per thread |
| `byn_loop_pfds`, `byn_loop_waits`, `byn_loop_nfds`, `byn_loop_fdcap`, `byn_loop_children`, `byn_loop_nchildren`, `byn_loop_childcap`, `byn_loop_child_waiters` | `:5706-5713` | a wait registered on one thread would be invisible to the home's poll |

Fix: one macro in `bayan-rt.h`, used at exactly these declarations. It expands to `_Thread_local` normally and to
nothing under `BYN_FIBER_THREAD`. Then all of this state is process-wide, `byn_fiber_swap_state` works unchanged, and
`byn_fiber_now` is set in `switch` as today. This is safe because:

- the POSIX runtime starts no threads of its own (no `pthread` in `runtime/`; `CreateThread` is Windows only, `:4288`,
  `:7835`), and no generated code declares `_Thread_local` (checked under `src/`);
- exactly one fiber runs at a time, and every handoff passes through the mutex, which orders the memory accesses.

Not touched: the Windows cache (`:5012-5013`), the ASM cache (`:5029-5030`), the Windows loop state (`:6022-6027`).

Already process-wide statics, safe for the same reason: `byn_context` (`:1485`, saved per fiber at `:5145`),
`byn_out_buf` (`:294-295`), the ownership table (`:183-185`), the symbol table (`:2625-2630`), `byn_loop_wake` and
`byn_loop_sigchld` (`:5715-5716`), `byn_children_live` (`:6578`), the stdin queue (`:7667-7674`).

Per-thread state that stays per-thread and needs a check, not a save:

- **Signal mask.** `sigprocmask` at `:4494-4524` and `:5757`, `:5761` now acts on one fiber's thread only. A thread
  inherits its creator's mask. Check that no `byn_fiber_create` or `byn_fiber_switch` runs between a block and its
  restore (`:5772-5781`, `:6583`). The SIGCHLD handler (`:5719`) only writes to the wake pipe, so any thread may run it.
- **errno.** Per thread, so now per fiber. No code may rely on `errno` across a switch; none should today.
- **SIGPIPE on macOS.** The one change allowed outside the fiber backend (owner, 2026-12-09): under `BYN_FIBER_THREAD` on `__APPLE__`, `byn_stdout_flush_locked` clears `errno` before `fwrite` and before `fflush`, records `EPIPE` immediately after each call, and calls `raise(SIGPIPE)` when either fails with `EPIPE`. macOS sends SIGPIPE to the process, not the writing thread, so a parked thread could take it after the writer had gone on to `abort()` (`child-abort.c` closed-stdout died of SIGABRT).
- **Multi-worker rebase (0.5.10).** Spec 027 phase 2 added concurrent worker threads (`Io.Evented(workers: n)`) and `Io.Hosted` after this plan was drafted. Instead of dropping `_Thread_local` to process-wide globals, `BYN_FIBER_THREAD` keeps per-worker state and the baton mutex in a per-carrier struct (`byn_fiber_carrier`) shared by a worker's OS thread and all fiber pthreads it spawns, so distinct workers still run concurrently.

### Panics across the handoff

- A panic's state is per fiber through `byn_fiber_saved`, as today. Nothing changes.
- A handler's `longjmp` (`:135`) stays on one thread: the handler chain is per fiber, and a fiber never changes thread.
- A panic nobody handles ends in `abort()` (`:146`, `:111`) on the fiber's own thread. That ends the whole process,
  with the same stderr. The parked threads are not joined.
- `exit()` on a fiber thread (`byn_todo_str`, `:164`) runs the `atexit` handlers (`:1462`) on that thread while the
  others stay parked. They hold no lock, so it cannot block on them.
- A failure in one fiber reaches its scope as a status (`byn_scope_child_main`, `:8093-8097`), not as a panic. That
  path has no backend code.

### Several schedulers (`sched`)

- Scheduler state is process-wide under this backend, so `byn_sched_state_now` (`:5351`) gives the same answer on
  every fiber thread.
- `provide io:` (`:6478-6535`) creates the inner home with `byn_fiber_create` (`:6502`). It gets a thread like any
  fiber and runs `byn_sched_loop` and `poll` there. `poll` does not care which thread calls it.
- `f->sched` and `byn_sched_push` (`:5423`) are data only. Nested blocks still pass one baton.
- The inner home never ends, so `:6522` is the "destroy a fiber that is not done" path above.

### Windows

No change in behaviour. Windows takes the first branch of the selection and never defines `BYN_FIBER_THREAD`. The
macro at the shared declarations expands to `_Thread_local` there.

## Test plan

### Fil-C gate: the cases that must now run

- **Set.** Every `run/` case that today ends with "fibers are not supported on this target" under Fil-C. Task T1 writes
  the exact names from the gate's own output (`tmp/hardening/filc-cell/out/*.stderr`).
- **Size.** A keyword count gives about 101 of 543 `run/` cases: scope (29), cancel (15), channel (9), child (7),
  spawn (6), simulated (6), shield (5), fiber (4), stdin (3), ide (3), provide, l060, io, defer, blocking (2 each),
  and five single cases. This is an estimate, not the list.
- **Pass condition.** `BAYAN_EXE=<driver> bash scripts/hardening/filc.sh` on wp1: every case of the set is in
  `golden N passed`, none is in `golden failed` or `timed out`, and `findings 0`.
- **No skip list** in `filc.sh` when (c) lands.

### Thread backend without Fil-C (Linux and macOS clang)

- Runtime C tests: `CC="cc -DBYN_FIBER_FORCE_THREAD -pthread" bash runtime/tests/run.sh` (`run.sh` splits `$CC`).
  `runtime/tests/fiber-switch.c:226-246` asserts cache counts and the guard page; it needs an arm for this backend,
  like its `_WIN32` arm at `:237`.
- Golden cases: `BAYAN_CC=scripts/hardening/cc-wrap.sh HARDEN_CFLAGS="-DBYN_FIBER_FORCE_THREAD -pthread"
  <driver> test tests/cases --only run/` with its own `BAYAN_CACHE`, the way `filc.sh:45-46` runs them. Expect the
  same pass count as the ASM backend.
- The same golden run with `-fsanitize=thread` added to `HARDEN_CFLAGS`: 0 reports. This checks the handoff ordering.
- `tools/fuzz/region-gen-check.sh` fibers family with `BAYAN_SCHED_SEED` (`:5431-5435`) under the force flag: same
  output per seed as the ASM backend.

### Break tests

1. In `switch`, skip the wait after the signal. Two fibers run at once: `runtime/tests/fiber-switch.c` and
   `run/fiber-yield-interleave` must fail, and the TSan run must report.
2. Stop restoring `byn_context` in `byn_fiber_swap_state`. A channel or arena case must fail.
3. Make the selection fall to the stub under `__FILC__` again. The gate on wp1 must show the set as failed.

Each break is made, seen to fail, and reverted. None is committed.

## Tasks

Day 1 is T1 to T4. Day 2 is T5 to T8.

| # | Task | Files | Done when | Est. |
|---|---|---|---|---|
| T1 | Probe Fil-C 0.687 pthreads on wp1, and record the baseline. A scratch C file under `tmp/`: create with a stack size, mutex, condition wait and signal, join, `pthread_exit` from a nested call, `setjmp`/`longjmp` and `abort()` on a non-main thread, 2000 parked threads. Then run the gate as is. | none (`tmp/` only) | Each probe item is marked works or fails. The names of the cases that hit the stub are saved. The gate's current counts are noted. | 2 h |
| T2 | The thread-local macro at the declarations in the table above. | `runtime/bayan-rt.h`, `runtime/bayan-rt.c` | `runtime/tests/run.sh` and the golden `run/` cases pass unchanged on the ASM backend. | 1 h |
| T3 | The `BYN_FIBER_THREAD` branch: selection, struct, create, switch, destroy, guard, entry. | `runtime/bayan-rt.c` | `runtime/tests/fiber-switch.c` builds with `-DBYN_FIBER_FORCE_THREAD` and its switch-order lines match. | 4 h |
| T4 | Runtime tests under the force flag. Add the backend arm to the cache and guard assertions. | `runtime/tests/fiber-switch.c`, `runtime/tests/run.sh` (only if a flag hook is needed) | `runtime/tests/run.sh` with the force flag: 0 failed on macOS and Linux. Without the flag: unchanged. | 2 h |
| **Check point** | End of day 1. | | T1 probe has no "fails" on a needed primitive, and T4 is green. If not, stop and go to the fallback. | |
| T5 | Golden `run/` under the force flag, plain and with TSan. Break tests 1 and 2. | none, or fixes in `runtime/bayan-rt.c` | Same pass count as ASM. TSan 0 reports. Both breaks fail, then are reverted. | 2 h |
| T6 | Regenerate the copies of the runtime. | `src/driver/runtime.byn` (`scripts/selfhost/gen-driver-files.sh --write`), `bootstrap/` | `gen-driver-files.sh --check` and `scripts/ci/bootstrap-fresh.sh` pass. | 0.5 h |
| T7 | The gate on wp1. Break test 3. | none, or fixes in `runtime/bayan-rt.c` | `filc.sh`: every case of the T1 set passed, findings 0. | 3 h |
| T8 | Words. Fix the header comment (`bayan-rt.h:686-692`) and the release step. | `runtime/bayan-rt.h`, `docs/RELEASING.md` | Both name the thread backend. No text says fibers are unchecked under Fil-C. | 0.5 h |
| **Check point** | End of day 2. | | T7 is done. If not, the fallback. | |

Total: about 15 hours in the 2 days.

### Fallback (d)(iii), only if a check point fails

| # | Task | Files | Done when | Est. |
|---|---|---|---|---|
| F1 | A skip list of the T1 case names, read by the gate. The gate prints `unchecked N` and the names, and does not count them as failed or as findings. | `scripts/hardening/filc.sh`, a list file beside it | `filc.test.sh` covers: a listed case is reported unchecked; an unlisted failing case still counts. | 2 h |
| F2 | The expiry. The gate fails when the release version is 0.6.0 or later and the list is not empty. | `scripts/hardening/filc.sh`, `scripts/hardening/filc.test.sh` | A test with version 0.6.0 and a non-empty list exits non-zero. | 1 h |
| F3 | Record it. | `docs/RELEASING.md`, decision 020 | Both say the list exists and ends at 0.6.0. | 0.5 h |

T2 can stay merged under the fallback. T3 stays on its branch.

## Risks

- **Performance.** A switch becomes two lock operations and an OS context switch, microseconds in place of
  nanoseconds. Every live fiber holds a thread and 1 MiB of reserved address space. The backend is for the gate and for
  tests only; no release binary uses it. The limit on live fibers is the OS thread limit (on wp1 WSL: `ulimit -u`,
  `/proc/sys/kernel/threads-max`). T1 measures 2000 parked threads. A case that needs more fails with the new
  `pthread_create` panic, not silently. No cap is added.
- **Deadlock in the handoff.** A lost signal, a missed `run` reset, or a join of a thread that never leaves. Guards:
  the flag under the mutex, the wait loop, TSan, break test 1. A hang shows as `timed out` in the gate (`filc.sh:49`),
  which counts as failed, not as a finding.
- **Golden outputs.** The order of fibers is set by the scheduler queue, not by the OS, because only one runs. So the
  outputs should not change, and `BAYAN_SCHED_SEED` should replay the same. The exception is real-time cases
  (`fiber-sleep`, `blocking-sleep`, `defer-shield-grace-expires`): slower switches under Fil-C could move a result
  across a deadline. Io.Simulated cases use the virtual clock and are not affected.
- **Fil-C pthread support.** The pin is `FILC_VERSION=0.687` (`versions.env:2`, x86_64 asset at `:3-4`). Nothing about
  its pthread support was checked for this plan. T1 must verify on wp1: `pthread_create` with a stack size attribute;
  mutex and condition variables; `pthread_join`; `pthread_exit` from a nested frame (if it fails, the `provide io:`
  home thread is left parked and detached); `setjmp`/`longjmp` on a non-main thread; `abort()` on a non-main thread
  still gives exit 133 with "filc user error: abort() called" (`filc.sh:70-74` depends on it); `exit()` with parked
  threads; `sigprocmask` per thread; that 1 MiB is enough stack for Fil-C frames in the deepest fiber case.
- **Signal masks** are per thread now (see Thread-local state). A fiber created while fatal signals are blocked would
  keep them blocked.
- **`fork` on a fiber thread** (`byn_spawn_posix`, `:4652`; the test at `fiber-switch.c:241-244`). The child has only
  the calling thread. It must not switch fibers before `exec`. Check in T4.

## Open points

- `bayan-rt.c:4956-4957` says the gate "lists the fiber cases as unchecked". `filc.sh` on this branch has no such list.
  Under the stub those cases fail the golden run. Their stderr has Fil-C's `filc panic` line from `abort()`, their
  expected exit is 0, so `filc.sh:72-75` may count them as findings. T1 records which it is.
- The date of the 0.5.0 cut is not in the repo. The 2 days are counted back from it by the owner.
- Where the gate reads the release version for the expiry (F2) is not decided.
