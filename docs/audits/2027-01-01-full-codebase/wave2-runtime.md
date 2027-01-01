# Wave 2 Audit — Section 6: C Runtime (`runtime/bayan-rt.c`, `runtime/bayan-rt.h`)
Status: fixed (branch `fix/w2-runtime` at `d42d519042a`; pending merge + `wp1` full suite)
Release: 0.5.11
Sources: subagent `0c5fed40-3593-4625-aff6-b7c1c50785c8` (`Gemini Neon (High)`) against `43005dca6c`

Verdict: **3 HIGH, 3 MED** across `runtime/bayan-rt.c` and `runtime/bayan-rt.h` — **all 6 fixed on `fix/w2-runtime` (`d42d519042a`)**.

---

## Findings & Fixes

1. **`W2-RT-1` [HIGH] `runtime/bayan-rt.c:15803-15808` (`byn_channel_send`), `15863-15867` (`byn_channel_receive`), `14545-14550` (`byn_stdin_acquire`), `17074-17080` (`byn_async_mutex_lock`) — Dangling stack-node UAF / stale fiber pointer on `Io.Blocking` deadlock panic**
   - **Issue:** All 4 paths linked stack-allocated `&w` (or set `ch->receiver = self`) and unlocked, then called `byn_sched_park_on`, which panicked via `byn_sched_deadlock` without unlinking (`Test.assertPanics` `longjmp`s out, leaving the waiter list pointing at dead stack memory).
   - **Repro:** Under `provide io: Io.Blocking`, fill a cap-1 channel, call `Test.assertPanics { tx.send(2) }`, then drop the channel (`byn_channel_receiver_drop` walks popped `&w`).
   - **Fix (`d42d519042a`):** Check `byn_sched_state_now()->kind == BYN_IO_BLOCKING` and invoke `byn_sched_deadlock` (with `waits_on` set) *before* linking `&w` / setting `ch->receiver` (after unlocking); covered by `runtime/tests/blocking-deadlock-catch.c` under ASan+UBSan.

2. **`W2-RT-2` [HIGH] `runtime/bayan-rt.c:12204-12212,12221-12234` (Windows `byn_sigrecv_receive` / `byn_sigrecv_close`) — UAF and waiter-list cycle**
   - **Issue:** `byn_sigrecv_close` unlinked only from the calling thread's `_Thread_local` `byn_sig_waiters`, never woke a parked `r->waiter`, and freed `r` (cross-thread close left the owning thread's list dangling; same-thread close UAFed `r` when a canceled waiter resumed). Concurrent `byn_sigrecv_receive(r)` from two fibers linked `r` twice, creating a cycle (`r->wait_next = r`) that hung dispatch/unpark.
   - **Repro:** Park fiber A on `SignalReceiver.receive()` on Windows, close `r` (or call `receive()` from fiber B on the same `r`).
   - **Fix (`d42d519042a`):** Guarded against double-receive and ensured safe cross-thread/same-thread wake & unlink before freeing `r`; verified clean via `zig cc -target x86_64-windows-gnu`.

3. **`W2-RT-3` [HIGH] `runtime/bayan-rt.c:14661-14671,14724-14731,8451` (Windows `byn_stdin_win_cancel` / `byn_stdin_win_collect`) — Data race and closed/recycled-HANDLE `CancelSynchronousIo`**
   - **Issue:** `byn_win_spawn` (`ninput < 0`, runnable on a worker thread since Windows `byn_worker_ensure` spawns threads) called `byn_stdin_win_cancel`, reading `byn_stdin_win.started` and `byn_stdin_win.thread` without `byn_stdin_lock` while `byn_stdin_win_collect` closed `thread` and set it `NULL` on EOF/broken pipe.
   - **Repro:** Worker 1 runs `Io.run` inheriting stdin while worker 0's `byn_stdin_win_collect` handles stdin EOF.
   - **Fix (`d42d519042a`):** Synchronized `byn_stdin_win` lifecycle and `CancelSynchronousIo` / `CloseHandle` under `byn_stdin_lock` with atomic state; verified clean via `zig cc -target x86_64-windows-gnu`.

4. **`W2-RT-4` [MED] `runtime/bayan-rt.c:15608,15634` (`M7` review, `byn_cancel_cell_cancel`) — Non-atomic `c->handles` read & `byn_worker_post_msg` under spinlock**
   - **Issue:** `c->handles <= 0` was a plain non-atomic read racing with atomic `byn_cancel_source_share`/`drop`. Also `byn_worker_post_msg(home, m)` (which calls `byn_worker_ensure` → thread/pipe creation that can panic) ran while holding spinlock `c->lock`; a panic there leaked `m` + the shared `c` handle and left `c->lock` permanently held (deadlocking cleanup `byn_scope_detach`).
   - **Repro:** Worker A calls `src.cancel()` while worker B calls `src.share()`/`drop()` (TSan race); or trigger `byn_worker_ensure` failure inside `cancel()` with a `defer panicking` / `assertPanics` scope attached to `c`.
   - **Fix (`d42d519042a`):** Switched to `byn_atomic_load(&c->handles)`, snapshotted target workers + shared `c` under `c->lock`, unlocked `c->lock`, and then allocated/posted cross-worker cancel messages; verified under TSan (3/3) and ASan+UBSan (10/10).

5. **`W2-RT-5` [MED] `runtime/bayan-rt.c:5536,5585` (`byn_io_read_stdin_bytes` / `byn_io_read_stdin_some`) — Unlocked `byn_stdin_ahead` drain race**
   - **Issue:** Process-global `byn_stdin_ahead` was drained (and `free`d when `cap > BYN_CHILD_CHUNK`) without `byn_stdin_qlock`, racing with a scheduled fiber's `Io.stdin.read`/`readLine` on another worker.
   - **Repro:** Worker 0 runs `Io.stdin.readLine(max:)` while worker 1 calls `Io.stdin.readAllBytes()`.
   - **Fix (`d42d519042a`):** Guarded `byn_stdin_ahead` drains under `byn_stdin_qlock`; verified under TSan and ASan+UBSan.

6. **`W2-RT-6` [MED] `runtime/bayan-rt.c:14972-14975,15190` (`byn_fiber_cancel` / `byn_scope_cancel_child`) — Unbounded recursive inbox drain before `w->canceling = true`**
   - **Issue:** `byn_worker_drain()` ran *before* `w->canceling = true`; drained `BYN_MSG_CANCEL_CELL` / `BYN_MSG_CANCEL_CHILD` messages re-entered `byn_fiber_cancel` with `w->canceling == false`, permitting unbounded recursive draining on the stack under continuous cross-worker cancels.
   - **Repro:** Flood a worker's inbox with `BYN_MSG_CANCEL_CHILD` / `BYN_MSG_CANCEL_CELL` while canceling.
   - **Fix (`d42d519042a`):** Guarded the drain-and-cancel sequence with `w->canceling = true` (`runtime/bayan-rt.c` and regenerated `src/driver/runtime.byn`).

---

## Verification Status (`fix/w2-runtime` @ `d42d519042a`)

- Wave 1 `M7` (`byn_cancel_cell_local` & Dekker `SEQ_CST` ordering against `byn_scope_attach`) verified clean.
- `runtime/tests/blocking-deadlock-catch.c` added and wired into `runtime/tests/run.sh`.
- ASan+UBSan: `10/10` runtime concurrency/cancel/deadlock tests PASS.
- TSan: `3/3` multi-thread runtime tests PASS.
- Windows cross-compile (`zig cc -target x86_64-windows-gnu`): `0` warnings/errors.
- `scripts/selfhost/gen-driver-files.sh --check` (`src/driver/runtime.byn` sync): PASS.
