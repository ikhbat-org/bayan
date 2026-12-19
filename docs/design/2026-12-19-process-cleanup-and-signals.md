# `Process.cleanup` and `Signals`: design for 0.5.8 (2026-12-19)

Snapshot: 2026-12-19, the design for 0.5.8.

Source: Lawh's Harf asks (`docs/handoffs/2026-12-18-reply-lawh-harf.md` rows #1 and #3), reviewed by Neon on
2026-12-19 against the spec and the runtime. The owner was away; the defaults below are the conservative picks, and
the two open points at the end go to `docs/bayan-questions.md`.

## 1. `Process.cleanup`: a restore hook that always runs

Shape: `Process.cleanup = f`, assigned like `Panic.handler`. Spec §3.10 and §7.6 forbid the `onX` prefix for stored
hooks (BYN2230), so the name is a noun. A scoped `defer` is not enough: plain `defer` does not run on a panic or on a
fatal signal.

```bayan
void restoreTerminal() {
    unsafe because "async-signal-safe terminal restore" { tcsetattr(0, TCSAFLUSH, ref savedTermios) }
}

void main() {
    Panic.handler = onCrash
    Process.cleanup = restoreTerminal
    run()
}
```

Rules:
1. It may be assigned only in a leading statement of the entry `main`, beside `Panic.handler` in either order, and at
   most once. A library may not assign it; use the diagnostic family of BYN2614. The binder checks `Panic.handler`
   with a literal `a == firstStatement` (`src/semantics/binder3.byn` ~1279-1289). Relax that to "the leading hook
   statements of `main`", so that setting both hooks works.
2. The body has the restrictions of `defer panicking` and `Panic.handler`: no `alloc`, no `suspend`, no `try`, no
   `return` or `break`, and no assignment to outer state or capture of locals. It may make `unsafe` `extern c` calls
   and use unbuffered `Stderr.write`, and it must be async-signal-safe.
3. It runs **at most once**, guarded by an atomic exchange on `byn_cleanup_ran`. It runs:
   - on a normal return from `main`, after `main`'s `defer`s and before the final flush;
   - on `fails` out of `main`;
   - on a panic, after `defer panicking` and `Panic.handler` and before the trace and `abort()`. This includes the
     `BAYAN_MAX_MEMORY` panic, and because the body cannot allocate it cannot trip the limit again;
   - on an unclaimed fatal signal: SIGINT, SIGTERM, SIGHUP or SIGQUIT on POSIX, and CTRL_C, CTRL_BREAK, CTRL_CLOSE,
     CTRL_LOGOFF or CTRL_SHUTDOWN on Windows.
4. Order on a POSIX fatal signal: merge cleanup into `byn_forward_handler` (bayan-rt.c ~7256-7301) and install that
   handler whenever `Process.cleanup` is set. The handler first forwards the signal to the child groups (with the
   existing grace and kill), then runs cleanup, then sets `SIG_DFL`, unblocks the signal and calls `raise(sig)`,
   falling back to `_exit(128 + sig)`. It keeps an inherited `SIG_IGN`. Block {INT, TERM, HUP, QUIT} in `sa_mask`.
5. It does not run on SIGKILL, on a raw C `abort()`, or on a signal that an open `SignalReceiver` claims.
6. A panic inside cleanup aborts at once. `byn_panicking` is already set, or `byn_cleanup_ran` is, so cleanup does not
   run again.
7. Windows: in `SetConsoleCtrlHandler`, an unclaimed CLOSE, LOGOFF or SHUTDOWN runs cleanup and returns FALSE.

## 2. `Signals`: signals as events

```bayan
public union Signal { resize  stop  resume  interrupt  terminate  hangup  quit }

public struct unique SignalReceiver {
    public Signal? receive() uses suspend
    public void close(move this) uses process
}

public struct Signals {
    public static SignalReceiver open(ReadOnlySpan<Signal> signals, i64 capacity = 16) uses process, alloc fails IoError
    public static void stopNow() uses process
}
```

Rules:
1. `open` installs handlers for the listed signals. It fails `IoError.alreadyExists` if an open receiver already
   claims one of them. A `capacity < 1` traps, and a constant `< 1` is BYN6011, as with `Channel.open`.
2. A `SignalReceiver` is `unique`, not sendable and not shareable: it is bound to the event loop of the worker that
   opened it, like `Receiver<T>` and `Child`.
3. Repeats of one signal coalesce: there is at most one pending bit per case until it is received.
4. `receive()` parks the fiber and unwinds cleanly when the fiber is cancelled. It returns `null` only after `close`.
   Under `Io.Blocking` with nothing pending it panics with the §13.1 message.
5. `.stop` (SIGTSTP) does not stop the process. The app restores the terminal and calls `Signals.stopNow()`, which
   raises SIGSTOP. SIGCONT arrives as `.resume`.
6. Dropping or closing the receiver restores the previous disposition of each signal it claimed. For INT, TERM, HUP
   and QUIT the disposition goes back to the runtime's fatal-signal handler while `Process.cleanup` or child
   forwarding is active.
7. One dispatcher handles INT, TERM, HUP and QUIT. A signal that an open receiver claims goes to the receiver's pipe:
   no forwarding, no cleanup and no exit. Any other signal takes the forward, cleanup and re-raise path.
   `byn_forward_install` must not overwrite a receiver's handler.
8. Delivery uses the receiver's own non-blocking `O_CLOEXEC` self-pipe plus an atomic `pending_mask`. The handler
   sets the bit and writes one byte; `EAGAIN` means a wake is already pending. `receive()` reads the mask first and
   otherwise parks on `byn_sched_wait_fd(pipe[0], BYN_WAIT_READ, …)`. Do not reuse `byn_loop_wake`: it is drained and
   discarded.
9. Compute and other worker threads already start with every signal blocked (`byn_worker_ensure`), and children
   start with `SIG_DFL` and an empty mask. Keep both.
10. Windows: CTRL_C and CTRL_BREAK map to `.interrupt`; CLOSE, LOGOFF and SHUTDOWN map to `.terminate`. Delivery is a
    completion packet with a new `BYN_LOOP_KEY_SIGNAL` posted to `byn_loop_port()`. `.resize`, `.stop`, `.resume`,
    `.hangup` and `.quit` are accepted and never fire, and `stopNow()` is a no-op.

## 3. Golden tests

- `run/process-cleanup-return`: `defer`, then cleanup.
- `run/process-cleanup-fails`: `defer failing`, then cleanup.
- `run/process-cleanup-panic`: the order `defer panicking`, `Panic.handler`, cleanup, then the trace.
- `run/process-cleanup-sigterm`: the program sends itself SIGTERM; check the cleanup output and exit 143.
- `run/process-cleanup-once`: a panic in cleanup does not run cleanup a second time.
- `run/process-cleanup-with-panic-handler`: both hooks, in both orders.
- `diag/process-cleanup-misplaced`: cleanup set after another statement, set twice, or set in a library.
- `diag/process-cleanup-effects`: `alloc` or `suspend` in the cleanup body.
- `run/signals-resize`: a SIGWINCH arrives as `.resize`, and two in quick succession coalesce.
- `run/signals-stop-resume`: a SIGTSTP arrives as `.stop` and the process does not stop.
- `run/signals-drop-restores`: after the receiver drops, SIGTERM gives exit 143 and runs cleanup.
- `run/signals-conflict`: a second open fails with `alreadyExists`.
- `run/signals-cancel`: a `scope(timeout:)` cancels `receive()` and the next signal is still delivered.
- `run/signals-blocking-io`: `receive()` under `Io.Blocking` panics.

Mark every signal case `// os: unix`.

## 4. Open points (defaults in force)

- **Q-a:** cleanup runs directly in the POSIX signal handler, not on a `sigwait` thread. Default: in the handler.
- **Q-b:** while a child runs, a `SignalReceiver` that claims `.interrupt` or `.terminate` takes precedence over
  forwarding: the app owns the shutdown, and dropping a `Child` kills its tree. Default: the receiver takes
  precedence.
