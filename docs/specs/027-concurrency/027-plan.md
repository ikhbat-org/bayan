# 027 — Plan
Spec: ./027-spec.md

Status: draft
Release: unscheduled (phase 1 planned for 0.5.0, with spec 023's units (#9) and spec 028's `Duration` and `Uptime`)
Sources: `./027-spec.md` (owner decisions D1–D8, 2026-11-23; owner answer on `Untrusted`, 2026-11-27);
`docs/bayan-concurrency.md`; `docs/memory-leaks.md`; `docs/bayan-library-tiers.md`;
`docs/specs/028-units-duration-uptime/028-spec.md`; `docs/specs/023-spec-catch-up/023-spec.md`

## Approach
Phase 1 is one worker thread running many fibers. Every piece of it lives in three places: the C runtime
(`runtime/bayan-rt.c`, copied into `src/driver/runtime.byn` by `scripts/selfhost/gen-driver-files.sh`), the emitter's
lowering of suspend points, and the checker's rules for `scope`, `spawn`, borrows and effects.

The lowering is the central choice. A function with the `suspend` effect (declared or inferred) lowers to C as a
function with an error channel, whether or not it fails, and that channel has one hidden status, cancel. Cancel
points are emitted only at `suspend` calls: a call to a `suspend` function, a suspend point, and an indirect call (a
lambda, a function value, an interface method) whose function type has `suspend`. `Fiber.checkCanceled()` uses
`suspend` and is a suspend point (R8, owner 2026-12-04, L15), so a function that calls it has `suspend` like any
other; the pure `Fiber.isCanceled()` is no cancel point. There is no separate "may be canceled" bit: the plan's earlier
emitter-internal `mayCancel` closure is dropped. A suspend point that finds a cancel pending returns cancel. The
emitter propagates it like an error through every frame, runs `defer`, bare `defer failing` and `defer canceling` on
the way, skips `defer failing (e)`, and never lets a `catch` take it. The status names its target scope: only that
scope turns it back into a normal exit (R6b) or into `DeadlineError.exceeded` (R5), any other scope boundary passes
it on, and when an inner and an enclosing cancel are both pending the fiber keeps the outermost target (R6b's "a
cancel of an enclosing scope … continues outward"). Nothing in the source language sees the status: it is in no
`fails` list.

Parking is real stack switching: a parked fiber keeps its C stack and the worker runs another fiber. So fibers stay
colorless, and a library function that reads a child's pipe works the same from `main` or from a spawned child.

A program with no `suspend` function emits no fiber calls. The runtime's fiber code is reached only from emitted
calls, so the compiler (R13) and the bootstrap stay free of it. Their C still changes in one place: `byn_errors[]`
and `byn_exit_codes` hold a row for every built-in variant (`src/emitter/cprint/program.byn:37`; `IoError` is bound in
every program, `src/semantics/builtins.byn:208`), so the new built-in sets and `IoError` variants change `bootstrap/`
and every existing `tests/cases/emit/run-c.sha256` line once, in T4. That diff is checked to touch only those rows
and the user error codes after them; after T4, `run-c.sha256` changes only for new cases.

Order: the spec revision first (the §13 rewrite and its companions, spec Goals), then the parser, the runtime core,
the checker and the emitter for `scope`/`spawn`, then cancellation sources, deadlines, channels, the `Io`
implementations, stdin, child processes, the abort path, `wasm32`, bounds and the IDE rows. Each task lands with its
golden cases.

```cs
i32 streamLog(ref Sender<Untrusted<string>> lines) uses process, suspend, alloc fails IoError, ChannelError {
    var child = try Io.start("git", args: ["log", "--oneline"])
    var output = child.takeStdout() ?? return -1
    while let line = try output.readLine(max: 1048576) {
        try lines.send(line)
    }
    return try child.wait()
}
```

## Decisions
1. **Fiber stacks.** Chosen: fixed-size stacks, 1 MiB reserved per fiber and committed by the OS on first touch, with
   one `PROT_NONE` guard page of `sysconf(_SC_PAGESIZE)` bytes below each (16 KiB on macOS AArch64; POSIX `mmap`;
   Windows `CreateFiberEx` with 64 KiB committed and 1 MiB reserved, whose guard page the OS keeps). Freed stacks go
   to a cache of at most 16 and the rest are unmapped. An overflow faults on the guard page and the process dies, as
   a thread-stack overflow does today; there is no overflow handler in phase 1. Context switches are a short assembly
   switch for x86-64 SysV and AArch64 (the `linux-*` and `macos-*` targets of `targetNames` in `src/driver/cc.byn`)
   and the Fibers API on `windows-*`. The switch saves each ABI's callee-saved state: x86-64 SysV `rbx`, `rbp`,
   `r12`–`r15`, `rsp` and the MXCSR and x87 control words; AArch64 `x19`–`x28`, `fp`, `lr`, `sp` and `d8`–`d15`.
   Rejected: segmented or growable stacks. The C backend has no stack maps, so a stack cannot be moved or grown in
   place, and C frames from libc or a future `extern c` cannot be split. Rejected for the switch: `ucontext`, which
   musl (the `linux-*` triples are `*-linux-musl`) does not provide and which makes a signal-mask syscall per switch.
   Provisional values (1 MiB, 16 cached): measured against the R14 bound in T17 and the P1 benchmark in T18, once
   those exist.
2. **Event-loop backend.** Chosen: one loop interface in the runtime with two backends in phase 1: `poll(2)` on POSIX
   (stdin, the parent ends of child pipes, one wake pipe, a `SIGCHLD` handler that writes to the wake pipe, a timer
   heap on `byn_io_monotonic_nanos`) and an I/O completion port on Windows, which learns of child exits through
   `RegisterWaitForSingleObject`. One worker watches a handful of descriptors, so `poll` costs nothing measurable
   there. `poll` cannot wait on a pid, and pipe EOF is not an exit (a child may close its pipes and keep running, and
   a grandchild may hold them open), so on each wake the loop reaps only the pids on its live-children list with
   `waitpid(pid, &status, WNOHANG)`. `Io.run` already waits for its own pid that way (`runtime/bayan-rt.c:4444`), so
   neither steals the other's child. The handler is installed with `SA_RESTART | SA_NOCLDSTOP` when the first
   streamed child starts. Rejected: kqueue and epoll in phase 1. They pay off with many descriptors and many workers
   (phase 2 sockets and `.perCore`), and each extra backend adds platform-specific code that must pass P1–P4 first.
   Phase 2 swaps in kqueue and epoll behind the same interface.
3. **Method names.** Chosen: `Io.start(…)` returns a `unique` `Child`. `child.read(max:)` is spec 023 R14's
   combined next-chunk read (stdout or stderr, whichever is ready). `child.takeStdin()`, `child.takeStdout()` and
   `child.takeStderr()` split off `unique` `ChildStdin` and `ChildReader` handles, once each (a second call returns
   `null`). `ChildReader` and `Io.stdin` get `readLine(max:)`, and `ChildReader` gets `read(to:)`; `Io.stdin.read(to:)` becomes the same suspending chunk read (Needs decision 2, Q1326). `ChildStdin` gets `write(_)` and
   `close(move this)`. `child.wait(move this)` returns the exit code. `readAll()` and `readAllBytes()` keep their
   names and their blocking behavior. Rejected: `Io.spawn` for the child, which
   reuses the fiber keyword for a different thing; and spec 023 R14's `read(into:)` spelling, which would rename the
   shipped `Io.stdin.read(to:)` (§15.1). Q1326 kept the particle: the child chunk reads are `read(to:)` too, and `Io.stdin.read(to:)` is the same suspending read. The chunk reads fill a caller's buffer (Needs decision 2, answered (c), Q1326).
4. **Kill-wait and per-line cap defaults.** Chosen: dropping a running `Child` sends `SIGKILL` to its process group
   (POSIX) or calls `TerminateJobObject` (Windows), then parks the dropping fiber for at most 1 s while the event loop
   waits for the exit; past that it writes one line to stderr naming the pid and continues, and the event loop reaps
   the child later. The wait runs as a shield, so a pending cancel does not cut it short, and other fibers run
   meanwhile (P1). Dropping a `Child` is therefore a suspend point: a function that drops one infers `suspend`, and
   `Io.start` has `suspend` too (R8b's criterion, `docs/specs/027-concurrency/027-spec.md:231`), so an owner already
   has it. Under `Io.Blocking` the wait blocks the thread, as every OS wait there does (R12). `readLine` has no default: `max:` is a
   required argument, and the examples and docs use 1 MiB. `read(max:)` defaults to 64 KiB, the size of one half of
   `Io.run`'s bounded capture. Rejected: `SIGTERM` first with `Io.run`'s 2 s grace (`BYN_RUN_GRACE_MS`): a child that
   ignores it would miss P3's 100 ms, and a caller that wants a graceful stop closes stdin and calls `wait()`.
   Provisional (1 s, 64 KiB, the 1 MiB used in docs): the kill-wait measured against P3 in T18, the chunk default and
   the line size against the R14 bound in T17.
5. **Child results out of the child arena (R2).** Chosen: relocate on exit. A child runs with a child arena as
   `context.allocator`. When it ends, the spawn thunk relocates its result, or its error payload if it failed
   (`IoError.signaled` carries two strings), into the parent's allocator, then frees the arena. Relocation is
   emitter-internal: the deep walk `copy()` lowers to, extended to `unique` types, so a user `unique` struct with
   `string` fields is relocated field by field while `copy()` itself stays unavailable on it (R9, D8). The runtime
   allocates its handles (`Sender<T>`, `Receiver<T>` and their channel, `Child`, `ChildStdin`, `ChildReader`) from its
   own heap, not `context.allocator`, and frees them in their `unique` drop, so relocation moves their pointer.
   Channels: `send` relocates the value into a slot buffer the channel owns, and `receive` relocates it into the
   receiving fiber's `context.allocator` and frees the slot buffer, so a streaming channel holds at most `capacity`
   items (R14). A child whose spawn call passes a `ref` argument or a mutable `Span<T>` runs in the parent's allocator
   with no arena, so nothing it stores through a parent borrow can dangle. A `ref` to a runtime handle is exempt,
   because none of its operations stores into the caller's allocator (`send` fills the slot buffer, `receive` and the
   child reads allocate in the child's own arena), so the Approach's `ref Sender<…>` worker keeps its arena. A
   `CancelSource` is `unique` over a reference-counted cell on the runtime heap (Decision 8, Needs decision 1
   answered), so relocation moves its pointer as for the other runtime handles, and a child holding one keeps its
   arena. The no-arena rule also covers collections: a list binds its allocator on first growth (`if (!l->alloc) l->alloc = byn_context;` in
   `src/emitter/cprint/builtin.byn`, line 212; the `alloc` field of `byn_map_hdr` in `runtime/bayan-rt.h`), so an
   empty parent list first grown inside a child arena would dangle. Rejected: restricting
   result types to values with no heap data, which fails R2's own criterion (a child returns a `string` it built).
   The copy's cost is measured in T6.
6. **`IoError` variants for streamed children.** Chosen: two new variants, `closed` (a write to a child's stdin after
   the child closed it; POSIX `EPIPE`, Windows `ERROR_NO_DATA` and `ERROR_BROKEN_PIPE`) and `lineTooLong(i64 limit)`
   (a line longer than `max:`). A streamed child killed by a signal fails with the existing
   `signaled(i32 signal, string stdout, string stderr)` with both strings empty. Rejected: a new payload-free
   `killed(i32 signal)` variant, which gives one fact two names and adds a switch arm to every caller; and `other` or
   `invalidInput` for the two new failures (`invalidInput` means "nothing was done", and a line read has consumed
   bytes). After `lineTooLong`, the next read continues inside the same line.
7. **`Io.Simulated` with real stdin and children.** Chosen: refuse the suspending forms. Under `Io.Simulated`,
   `Io.start`, `Io.stdin.read(to:)` and `Io.stdin.readLine(max:)` fail `IoError.unsupported`; the blocking `Io.run`,
   `Io.runBatch`, `readAll` and `readAllBytes` keep working as today, so the existing `test` blocks that
   call them do not change. A test that needs a real child writes `provide io: Io.Evented(workers: 1) { … }`.
   Rejected: passing OS waits through, which makes the simulated schedule depend on when the OS delivers bytes and
   deadlocks P2's shape (one fiber writes a child's stdin while another reads it) on a scheduler that blocks.
8. **`CancelSource` shared state.** Chosen: `CancelSource()` allocates one small cell (the canceled flag, an atomic
   handle count and an intrusive doubly linked list of attached scopes) on the runtime heap, as `Sender<T>`'s channel
   is (D8). The source is `unique`; `src.share()` makes another handle and counts it atomically, and the last handle's
   drop frees the cell (owner, 2026-12-04, L16; was: copies share a cell in `context.allocator`). A plain copy is
   BYN2780 (`diag/cancel-source-copied`). Each
   `scope(cancel:)` links a node kept in its own `byn_scope` frame into the cell's list on entry and unlinks it on
   exit, so one source attached to two live scopes (nested or siblings) cancels both, a cancel after every scope
   ended does nothing, and `isCanceled` still reads the flag. `CancelSource()` uses `alloc`. Rejected: a
   generation-checked runtime table like §9.6's `Handle<T>`. A slot freed at scope exit forgets a cancel made before
   attaching and loses `isCanceled` after the block (R6b needs both), and a slot kept forever grows with every
   request. Rejected: one attached-scope slot, which a second attachment would overwrite.
9. **Where the new names live.** Chosen: compiler built-ins bound in `src/semantics/builtins.byn`, as `Io` is today,
   with `std.fiber` (`Fiber`, `Channel`, `Sender`, `Receiver`, `Task`, `CancelSource`, `DeadlineError`,
   `ChannelError`) and `std.process` (`Child`, `ChildStdin`, `ChildReader`, `ChildChunk`, `ChildStream`) as their home
   in `docs/bayan-library-tiers.md`. Rejected: Bayān source under `lib/std/`, which cannot switch stacks or poll
   without `extern c` (spec 023 #17, not in 0.5.0).
10. **`async`/`await` and `#:io` diagnostics.** Chosen: new input-form codes BYN1081 and BYN1082, after the precedent
    of BYN1020 (`errdefer` is now `defer failing`); BYN0012 stays for every other reserved word. Rejected: a help line
    on BYN0012, which would give one code two meanings in the explain pages.

## Tech / dependencies
- No new tool or library. The runtime stays one C11 file built by zig or the system C compiler. It uses `mmap`,
  `mprotect`, `sysconf(_SC_PAGESIZE)`, `poll`, `sigaction` for `SIGCHLD`, `waitpid` with `WNOHANG`, `posix_spawn`
  with `POSIX_SPAWN_SETSIGDEF` (its set includes `SIGCHLD`), `POSIX_SPAWN_SETSIGMASK` and `POSIX_SPAWN_SETPGROUP` on
  POSIX, and `CreateFiberEx`, `SwitchToFiber`, `IsThreadAFiber`, `ConvertThreadToFiber`, named pipes with
  `FILE_FLAG_OVERLAPPED`, `CreateIoCompletionPort`, `RegisterWaitForSingleObject` and job objects on Windows.
- Spec 028 lands first: `Duration`, `Uptime` and unit literals (`50ms`) are the types of `timeout:`, `until:` and
  `Fiber.sleep(for:)`.
- Spec 023 #9 (units) lands first, through spec 028. Spec 023 #17 (`extern c`) is needed only by phase 3.
- Spec 026 lands before T1: T1 writes §8's built-in numbers after 026's numbering is in (Data / interfaces), and once
  `IoError` is `extensible`, adding `closed` and `lineTooLong` in T4 does not break switches. `IoError` extensible
  (rev 0025, BYN2412) shipped in 0.4.3; the user-declared `extensible` marker is still partial (CHANGELOG 0.4.3: spec 026 in progress).
- Spec 023 #16a (`provide` handlers and `Io.Simulated`) is not a prerequisite. T10 builds the minimal
  `Io.Simulated` that R12b needs, and #16a extends it.

## Changes by area
### Spec and documents
- `docs/revisions/` — new revision, next free number at T1 (0025 is planned by spec 026): the §13 rewrite and the
  companion edits the spec lists (§1, §2.4, §5.2 `share()`, §7.6, §7.7 and `Io.evented()`, §8, §9.2, §9.4, §14,
  §16.5, §20, §21.4, §23, Appendix A, design §12 and its `bayan new --script` row) — R1–R14, R20
- `docs/bayan-spec.md` §13 (line 1706), §8 (line 1395, built-in error numbering for `DeadlineError`, `ChannelError`
  and the new `IoError` variants), §15.1 (line 1801, the new stdin reads, `Io.start`, `Untrusted` results) — R5, R9,
  R10, R11, R14
- `docs/bayan-concurrency.md` §12 — the Blocking panic names the blocked fiber and its operation (D7) — R12
- `docs/memory-leaks.md` — catalog rows for fiber stacks, child arenas and child pipes; release-gate lines for the
  new bound blocks — R14
- `docs/bayan-library-tiers.md` (line 101 `std.process`, line 106 `std.fiber`) — the phase 1 members and their status
  — R8, R9, R10
- `docs/diagnostics/BYN1081.md` … `BYN1084.md`, `BYN6009.md` … `BYN6013.md`, `BYN3220.md` — new explain pages, each
  landing with the task that adds its code;
  `docs/diagnostics/BYN3217.md` from reserved to live; `docs/DIAGNOSTICS.md` and `docs/diagnostics-allocated.txt`
  regenerated by `scripts/docs/gen-diagnostics.sh` — R14
- `docs/specs/023-spec-catch-up/023-spec.md` row 23 and row 25 — note that spec 027 phase 1 covers them — R10, R13
- `CHANGELOG.md`, `docs/bayan-progress-log.md`, `docs/specs/README.md` (`scripts/docs/gen-spec-index.sh --write`)

### Lexer and parser
- `src/lexer/lexer.byn` (line 418, the `#:` trivia branch) — keep `#:` lines as trivia and record each directive's
  span and text for the parser, which reads `#:io evented`, `#:io blocking` and the input form `#:io threaded` — R12
- `src/lexer/tokens.byn` (`asyncKeyword`, `awaitKeyword`, line 145) — unchanged; the tokens stay reserved — D6
- `src/parser/recover.byn` (line 515, `reservedKeyword`) — `async` and `await` report BYN1081 instead of BYN0012 — D6
- `src/parser/stmts.byn` (`parseStatement`, line 57) — `scope` and `shield` as contextual keywords at the start of a
  statement before `{` or `( … ) {`, with `atContextual`; for the `(` form, `matchingClose`
  (`src/parser/stmts.byn:638`) finds the balanced `)` and the next token must be `{`, so a call statement
  `scope(x)` still parses as a call — R2, R4, R5, R6b, R7
- `src/parser/exprs.byn` (`parsePrefixed`, line 310) — `spawn` before a name on the same line (`breaksLine`,
  `src/parser/recover.byn:79`) starts a spawn expression, so `return spawn` followed by a newline stays a return of
  an identifier named `spawn` (D6) — R3
- `src/parser/stmts2.byn` (`parseDefer`, line 143; the contextual `failing`/`panicking` test, line 157) — `canceling`
  after `defer` — R6
- `src/parser/nodes.byn` (`DeferKind`, line 781) — a `canceling` case; new `ScopeStmt`, `ShieldStmt`, `SpawnExpr`
  nodes — R2, R3, R6, R7
- `src/parser/dump.byn`, `src/parser/dump2.byn` — the new nodes in the parse dump — R2, R3
- `src/parser/codes.byn` — BYN1081, BYN1082, BYN1083, BYN1084 with `// target:` comments — R12, R14

### Semantics
- `src/semantics/builtins.byn` — sources and bindings for `Task<T>`, `Fiber`, `CancelSource`, `Channel<T>`,
  `Sender<T>`, `Receiver<T>`, `Child`, `ChildStdin`, `ChildReader`, `ChildChunk`, `ChildStream`, `Io.start`, the new
  `Io.stdin` reads (beside `Io.stdin.read`, line 367, and the `name == "read"` test, line 1416); new
  `deadlineErrorSource` and `channelErrorSource` beside `ioErrorSource` (line 60); `closed` and
  `lineTooLong(i64 limit)` added to `ioErrorSource` — R3, R5, R6b, R8, R9, R10, R11
- `src/semantics/types.byn` (built-in type list, `ioInput` at line 92) — the new built-in types — R3, R9, R10
- `src/semantics/binder3.byn` (`bindContext`, line 1141; the handler-name test and BYN6007, lines 1146–1163) — `io`
  as a `provide` handler taking an `Io` value — R12b
- `src/semantics/binder*.byn` (statement binding, found by T4 before editing) — bind `scope` with its options
  (`limit:`, `timeout:`, `until:`, `policy:`, `cancel:`), `spawn`, `shield`; BYN6009 outside a scope; the scope's
  error set as the union of the body's and the children's, except under `policy: .collectAll`, where it is the body's
  alone and a child's set reaches the parent only through its `join()` (R3); plus `DeadlineError` with
  `timeout:`/`until:` and in every explicit `shield`; BYN6010; BYN6011. Options together: `timeout:` with `until:`
  takes the earlier deadline; `cancel:` with either ends the scope normally on a source cancel and fails it with
  `DeadlineError.exceeded` on the deadline, whichever comes first; a child's earlier failure beats both (R5); a
  dynamic `limit:` below 1 traps (R4) — R1, R3, R4, R5, R7
- `src/semantics/effects.byn` (`t23Primitives`, line 77; `analyzeEffects`, line 107) — `suspend` on `scope`, `join`,
  channel operations, `Fiber.yieldNow`, `Fiber.sleep`, `Io.start`, the dropping of a `Child` (Decision 4), child and
  new stdin operations, `Fiber.checkCanceled()` and a suspending `defer` body; none on `Fiber.isCanceled()`; BYN6012 when the target is
  `wasm32`; BYN6013 for an `Io.Evented(workers:)` constant other than 1 — R8b, R12, R20
- `src/semantics/flow.byn` (`t23Assign`, line 62) — definite assignment flows out of a `scope` block, but not out of a
  `scope(cancel:)` — R2, R6b
- `src/semantics/region.byn`, `src/semantics/region2.byn` — a spawn argument or method receiver (`spawn
  obj.method()`) borrowed by `ref` is exclusive until the task is joined or the scope ends (BYN3220 on a use, BYN3004
  and BYN3006 with a concurrency help line); one borrowed read-only cannot be mutated by the parent or a sibling for
  as long (BYN3004, `ModifiedWhileBorrowed`, `src/semantics/codes.byn:485`, with the same help line); a spawn that
  borrows a local declared in a block nested inside the scope, which dies before the scope ends, is BYN3002
  (`BorrowOutlivesSource`, `src/semantics/codes.byn:483`) with a concurrency help line; `Task<T>` borrows its scope
  (§9.4 rule 8, BYN3002 and BYN3003); BYN3217 for a borrowed `T` in `Channel<T>` — R1, R2, R3, R9
- `src/semantics/ownership.byn` (`isUnique`, line 218) — `Task<T>`, `Sender<T>`, `Receiver<T>`, `Child`, `ChildStdin`,
  `ChildReader` are `unique`; `join()`, `wait()` and `close()` consume — R3, R9, R10
- `src/semantics/express.byn` (`.unusedValue`, line 110) — a bare `spawn` statement is exempt from BYN3201 — R3
- `src/semantics/express.byn` (`b.sinkArgument` and `.untrustedSink`, lines 234–238) — `Io.start`'s program and
  arguments marked as a sink, as `Io.run`'s are, so BYN2786 applies — R10
- `src/semantics/codes.byn` — BYN6009–BYN6013 with `// target: 6xxx concurrency` and BYN3220 with
  `// target: 3xxx borrows` (Addendum A2, `docs/revisions/0017-addendum-a2-diagnostic-codes.md:57`); BYN3217 made live with a channel message; BYN6007's message
  gains `io`; BYN2606's help points to `defer canceling`; BYN2610's message names `defer canceling` — R6, R12b, R14

### Emitter
- `src/emitter/lctx.byn` (`LCleanup`, line 28) — a cleanup kind that runs on cancel, and the rule that
  `errdeferCleanup` with a binding does not — R6
- `src/emitter/lowerstmt.byn` (`deferStmt`/`errdeferStmt` cleanups, lines 113–119) — `defer canceling`; each
  `defer` body that reaches a `suspend` call wrapped in the implicit shield (a body that cannot suspend cannot be canceled, so pure
  defers keep today's C, R13, R20): its 5 s grace timer is armed only when a cancel is pending at entry or arrives
  mid-body, each `defer` gets its own, at expiry the rest of that body is abandoned and the next `defer` runs, and a
  panic unwind arms none (R7); `scope`, `shield` and the spawn thunk (child arena, relocation of the result or error
  payload, arena free); `return`, `break`, `continue` and `try` that leave a `scope` run its exit (cancel unfinished
  children, wait for all) as a cleanup, as they run `defer`; a `spawn` under `limit:` is a suspend point that parks at
  the cap and checks cancel — R2, R4, R6, R7
- `src/emitter/lowerexpr.byn` — cancel points only at `suspend` calls (Approach): calls to `suspend` functions,
  suspend points and indirect calls whose type has `suspend` check the cancel status and propagate it;
  `Fiber.checkCanceled()` lowers to the check alone, `Fiber.isCanceled()` to a read of the pending flag — R6, R8
- `src/emitter/cprint/expr.byn` (the `byn_io_read_stdin_some` and `byn_io_run_with` thunks, lines 501 and 551) — new
  thunks for the stdin reads, `Io.start` and the child handles — R10, R11
- `src/emitter/cprint/program.byn` (`int main`, line 225; `byn_errors[]`, line 32) — a program with `suspend` starts
  the runtime's `Io.Evented(workers: 1)` (or the `#:io` choice) around `main` and the test runner's `Io.Simulated`
  around tests; the new built-in error rows — R5, R9, R12, R12b, R13

### Runtime
- `runtime/bayan-rt.c`, `runtime/bayan-rt.h` (new section) — fiber stacks and switch, ready queue, timer heap, the
  `poll` loop and the IOCP loop, `Io.Evented(workers: 1)`, `Io.Blocking`, `Io.Simulated`, channels, cancel cells,
  scope bookkeeping (`limit:` cap, deadlines, first-failure cancel, the cancel target) — R2–R9, R12, R12b
- `runtime/bayan-rt.c` (`Io.Blocking`) — `spawn` runs the child inline to its end before the parent continues (R12);
  `Fiber.yieldNow` does nothing; `Fiber.sleep` and the kill-wait block the thread; a deadline is checked at every
  suspend point and bounds every OS wait, so a child sleeping past `scope(timeout:)` wakes at the deadline and
  unwinds — R5, R8, R12
- `runtime/bayan-rt.c` (`Io.Simulated`) — when every fiber is parked and no virtual timer is pending, it panics with
  the Blocking panic's text (D7) instead of hanging — R12b
- `runtime/bayan-rt.c` (`provide io:`) — `provide io: X { … }` runs its block on a new scheduler of kind X on the
  current thread; the entering fiber, and the outer scheduler's other fibers, resume only after every fiber of the
  block has ended, as the block is a scope. On Windows a scheduler calls `ConvertThreadToFiber` only when
  `IsThreadAFiber()` is false, and converts back only if it converted — R12b
- `runtime/bayan-rt.c` (`byn_panic_handlers`, line 70; `byn_panic_resume`, line 112) — the handler chain becomes
  per-fiber state swapped on every switch, as `byn_context` (`runtime/bayan-rt.h` line 301) does. An
  allocation-free `byn_kill_all_children()` (`SIGKILL` to each live group, `TerminateJobObject` on Windows, no wait)
  runs at both abort sites: before the `abort()` that ends the chain (line 127) and before the panic-in-a-handler
  `abort()` in `byn_panic_raise` (line 95). Out of memory already reaches the chain: every allocation failure calls
  `byn_panic("out of memory", …)` (for example line 1413), which raises through `byn_panic_resume` (line 107) —
  R12c, R10
- `runtime/bayan-rt.c` (`byn_io_read_stdin_some`, line 2848) — the suspending reads on fd 0 through `poll`, never
  `O_NONBLOCK` on 0–2. On every OS one stdin read-ahead buffer, which `read(to:)`, `readLine(max:)`, `readAll`
  and `readAllBytes` all drain first, so `readLine` makes no one-byte reads and bytes it read ahead are
  not lost to a later `readAll`. One stdin reader at a time: another fiber reading stdin parks in a FIFO waiter
  queue, so one `POLLIN` wakes one reader and no second blocking `read(0, …)` stalls the worker. On Windows a reader
  thread feeding the port fills the same buffer — R11
- `runtime/bayan-rt.c` (POSIX spawn, lines 4336–4351; the fork path, line 4213; the job object, lines 3936–3985) —
  `Io.start` with the same lookup and refusal rules as `byn_io_run_with` (line 4243), default signal dispositions
  (`SIGCHLD` included) and an empty mask on both paths: the fork path (`byn_fork_exec`, taken whenever `directory:`
  is given, line 4334) already calls `setpgid(0, 0)` for a grouped child (line 4213) and gains a `SIG_DFL` loop and
  `sigprocmask` before `exec`. Its own process group or job, parent pipe ends non-blocking, `SIGPIPE` ignored around
  each stdin write as at line 4385, a live-children list for drop, `wait` and abort, reaped as Decision 2 says.
  `take*()` moves the pipe's fd (on Windows its handle and `OVERLAPPED`) into the new handle, so the `Child`'s drop
  and `wait` close only untaken pipes; `byn_child` holds the pid or process handle, the group or job and the untaken
  pipes, and no split handle points into it — R10
- `runtime/bayan-rt.c` (`byn_io_monotonic_nanos`, line 4511) — the timer clock under `Io.Evented` and `Io.Blocking`.
  `Uptime.now()`, deadlines and `Fiber.sleep` read the active `Io`'s clock hook, which is the virtual clock under
  `Io.Simulated`, so `scope(until: Uptime.now() + 50ms)` in a test uses one clock — R5, R7, R8, R12b
- `src/driver/runtime.byn` — regenerated by `scripts/selfhost/gen-driver-files.sh`; `BYN_RUNTIME_VERSION` bumped —
  R13

### Driver and tooling
- `src/driver/scaffold.byn` (`scaffoldScript`, line 32) — `bayan new --script` writes no `#:io` line — R12
- `src/driver/` (where the entry file is chosen; T2 finds the file before editing) — BYN1084 for a `#:io` directive
  in any file but the entry file (the script, or the file with `main`), and for a second `#:io` in the entry file,
  so a library never chooses an `Io` (R12) — R12
- `src/driver/cc.byn` (`targetNames`, line 21) — the target name reaches the checker for BYN6012 (new field) — R20
- `src/driver/diagdocs.byn` — explain text for the new codes — R14
- `src/driver/bounds.byn` — new `bound: ` blocks for 10,000 spawns under `limit: 8` and a child streaming 100 MB — R14
- `scripts/release/memory-gate.sh`, `scripts/release/memory-gate.test.sh` — the new blocks — R14

### Cases
- `tests/cases/diag/`, `tests/cases/parse/`, `tests/cases/run/`, `tests/cases/emit/run-c.sha256` — listed under
  Testing — R1–R14, R20

### Not touched
- `bootstrap/` (regenerated only through `scripts/selfhost/land.sh` when `src/` changes, and its C must not grow fiber
  calls, R13), `src/sabk/` (spec 024's native backend; R13 asks only the C backend to compile these features),
  `lib/std/`.

## Data / interfaces
Signatures in Bayān form; effects as R8b gives them. `Duration` and `Uptime` are spec 028's.

```cs
// std.fiber
public struct unique Task<T> { public T join(move this) uses suspend fails … }   // the child's own error set
public struct unique CancelSource { public void cancel(); public bool isCanceled; public CancelSource share() }   // share(): atomic count
CancelSource CancelSource() uses alloc
public union error DeadlineError { exceeded }
public union error ChannelError { closed }
(Sender<T> sender, Receiver<T> receiver) Channel<T>.open(capacity: i64 n) uses alloc
public struct unique Sender<T> { void send(ref this, T value) uses suspend, alloc fails ChannelError; Sender<T> share(); void close(move this) }
public struct unique Receiver<T> { T? receive(ref this) uses suspend }
void Fiber.yieldNow() uses suspend
void Fiber.sleep(for: Duration d) uses suspend
void Fiber.checkCanceled() uses suspend
bool Fiber.isCanceled()

// std.process
Child Io.start(program, args:, directory:, env:) uses process, suspend, alloc fails IoError   // Io.run's parameters, without input: and timeout:
public enum ChildStream { stdout, stderr }
public struct ChildChunk { public ChildStream from; public Untrusted<List<u8>> bytes }
public struct unique Child {
    ChildChunk? read(ref this, max: i64 limit = 65536) uses process, suspend, alloc fails IoError   // null: both streams closed
    ChildStdin? takeStdin(ref this)
    ChildReader? takeStdout(ref this)
    ChildReader? takeStderr(ref this)
    i32 wait(move this) uses process, suspend fails IoError                                         // .signaled with empty strings
}
public struct unique ChildReader {
    Untrusted<List<u8>>? read(ref this, max: i64 limit = 65536) uses process, suspend, alloc fails IoError
    Untrusted<string>? readLine(ref this, max: i64 limit) uses process, suspend, alloc fails IoError   // .lineTooLong, .invalidUtf8
}
public struct unique ChildStdin {
    void write(ref this, ReadOnlySpan<u8> bytes) uses process, suspend fails IoError                   // .closed
    void close(move this)
}

// Io.stdin, new members (read(to:), readAll(), readAllBytes() unchanged)
Untrusted<List<u8>>? read(max: i64 limit = 65536) uses console, suspend, alloc fails IoError
Untrusted<string>? readLine(max: i64 limit) uses console, suspend, alloc fails IoError

// Io implementations (spelling of docs/bayan-concurrency.md:31)
Io Io.Evented(workers: i64 n)   // phase 1: n is 1; another constant is BYN6013, another value traps
Io Io.Blocking                  // a value, not a call
Io Io.Simulated                 // a value, not a call
```

- `scope` options: `limit: i64`, `timeout: Duration`, `until: Uptime`, `policy: .collectAll`, `cancel: CancelSource`.
  `shield(timeout: Duration = 5s)`. `readLine` returns the line without its `\n` or `\r\n`; at EOF a last line without
  a terminator is returned, then `null`.
- Contracts:
  - `child.read(max:)` reads only the streams not taken; after both `takeStdout()` and `takeStderr()` it returns
    `null`.
  - Dropping a `ChildStdin` closes it as `close()` does; `close()` makes the point explicit.
  - `child.wait()` closes an untaken stdin first, so a child reading stdin sees EOF; a taken `ChildStdin` stays open
    until its own close or drop. A `ChildReader` taken before `wait()` keeps reading what the pipe holds until EOF.
  - After `IoError.invalidUtf8` the bad line is consumed and the next `readLine` starts at the next line.
  - `max:` below 1 on any read traps, as a dynamic `limit:` below 1 does (R4).
  - A `Task<T>` dropped without `join()` cancels nothing: its child runs until it ends or the scope ends, its result
    is dropped there, and under the default policy its failure still fails the scope.
  - `Sender<T>.close(move this)` ends that sender; `receive` returns `null` once every sender is closed or dropped
    and the buffer is drained (R9).
- Built-in error codes: `DeadlineError.exceeded`, `ChannelError.closed`, `IoError.closed` and
  `IoError.lineTooLong` take the next built-in numbers in the order of `byn_errors[]`
  (`src/emitter/cprint/program.byn`); the user-variant start in §8 moves past them. T1 writes the numbers after
  spec 026's numbering is in.
- Runtime ABI (new, `runtime/bayan-rt.h`): `byn_fiber` (stack, saved context, panic chain, context allocator, cancel
  state, name and source location for the Blocking panic), `byn_scope`, `byn_cancel_cell`, `byn_channel`, `byn_child`.
  A suspending runtime call returns `uint32_t` with a reserved cancel status that no `byn_errors[]` row uses.
- The Blocking panic: `panic: fiber `{name}` ({file}:{line}) waits on `{operation}`, which no running fiber can
  complete`.
- Diagnostics (next free in each area per `docs/DIAGNOSTICS.md`: 1xxx after BYN1080, 6xxx after BYN6008, 3xxx after
  BYN3219). Message text is a draft; T2, T4, T5, T10 and T15 fix it with the explain page.

| Code | Name | Area | Draft message | R |
|---|---|---|---|---|
| BYN1081 | AsyncAwaitInput | parser, `// target: 19xx input form` | `` `{0}` is not Bayān; run work at once with `scope { spawn … }` and `join()` `` | D6 |
| BYN1082 | IoThreadedInput | parser, `// target: 19xx input form` | `` `#:io threaded` is now `#:io evented` `` | R12 |
| BYN1083 | UnknownIoDirective | parser, `// target: 0xxx project` | `` `#:io {0}` is not an `Io` choice; write `evented` or `blocking` `` | R12 |
| BYN1084 | IoDirectiveMisplaced | driver, `// target: 0xxx project` | `` `#:io` chooses the program's `Io`, so it belongs once, in the entry file `` | R12 |
| BYN6009 | SpawnOutsideScope | effects and concurrency, `// target: 6xxx concurrency` | `` `spawn` is allowed only inside a `scope` block `` | R1 |
| BYN6010 | SpawnFailureLost | effects and concurrency, `// target: 6xxx concurrency` | `` `{0}` can fail and its task is not kept, so under `.collectAll` its failure would be lost `` | R3 |
| BYN6011 | CountBelowOne | effects and concurrency, `// target: 6xxx concurrency` | `` `{0}` must be at least 1 `` (`limit:`, `capacity:`) | R4, R9 |
| BYN6012 | SuspendOnWasm | effects and concurrency, `// target: 6xxx concurrency` | `` `{0}` suspends, and `wasm32` has no fibers `` | R20 |
| BYN6013 | WorkersNotOne | effects and concurrency, `// target: 6xxx concurrency` | `` phase 1 runs one worker; write `Io.Evented(workers: 1)` `` | R12 |
| BYN3220 | UsedWhileFiberBorrows | borrows, `// target: 3xxx borrows` | `` `{0}` is used while the task `{1}` holds `ref` to it `` | R2 |

Reused: BYN3217 (reserved, now live), BYN3002, BYN3003, BYN3004, BYN3006, BYN6002, BYN6007, BYN2024, BYN2601,
BYN2606, BYN2610, BYN2786, BYN3201 (exemption only), BYN0012 (other reserved words).

## Phases
### Phase 1 (0.5.0)
Spec 026 lands before T1 (Tech / dependencies). Each task lands the explain pages of the codes it adds.
- T1 Spec revision and companion edits; §8 numbers; library tiers rows; every new code (BYN1081–1084, BYN6009–6013,
  BYN3220) added to `docs/diagnostics-allocated.txt` as a `plan` row. Done when `bash scripts/docs/check.sh` passes.
- T2 Parser: contextual `scope`/`spawn`/`shield` (same-line `spawn`, `matchingClose` lookahead), `defer canceling`,
  BYN1081, the `#:io` directive reader, BYN1082, BYN1083, BYN1084 in the driver; `src/driver/scaffold.byn`.
- T3 Runtime core: stacks (page-size guard), the switch with each ABI's callee-saved registers, ready queue, timer
  heap with the clock hook, per-fiber panic chain and context allocator, the `poll` loop with the `SIGCHLD` wake and
  the IOCP loop. Every existing `run/` case still passes; the stack size and cache are measured in T17 and T18.
- T4 Checker for `scope`/`spawn`/`Task`: BYN6009, BYN6010, BYN6011, the error set (the `.collectAll` rule), option
  precedence, BYN3201 exemption, effects (`Io.start` and `Child` drop with `suspend`). The built-in sets
  `DeadlineError` and `ChannelError` and `IoError`'s `closed` and `lineTooLong` with their `byn_errors[]` rows: the
  one regeneration of `bootstrap/` and of every `run-c.sha256` line, diffed to show only those rows and the user
  codes after them (Approach).
- T5 Borrows and flow: BYN3220, help lines on BYN3002, BYN3004 and BYN3006, read-only spawn borrows, method receivers,
  locals of nested blocks, `Task<T>` escape, definite assignment.
- T6 Emitter: the cancel status with its target scope, emitted only at `suspend` calls, `scope`/`spawn`/`join`, scope exit on
  `return`/`break`/`continue`/`try`, first-failure cancel, `.collectAll`, `limit:` (spawn as a suspend point),
  child arenas and relocation of results, error payloads and `unique` values. Measures the relocation cost
  (Decision 5).
- T7 Deadlines and `shield`: `timeout:`, `until:`, `DeadlineError`, the implicit `defer` shield with lazy grace,
  `Fiber.*` including `Fiber.checkCanceled()` and `Fiber.isCanceled()`.
- T8 `CancelSource` and `scope(cancel:)`, the cell's list of attached scopes, `share()` and the atomic count.
- T9 Channels, `share()`, `close()`, slot buffers freed on `receive`, BYN3217 live.
- T10 `Io.Blocking` with its panic, `Io.Simulated` with its virtual clock and deadlock panic, `provide io:` and its
  nesting, `#:io` selection, BYN6007's message, BYN6013.
- T11 Suspending stdin reads on all three OSes, the shared read-ahead buffer and the waiter queue (the chunk read's
  shape, phase 1 Needs decision 2 (c)).
- T12 `Io.start` and the child handles on POSIX: `SIGCHLD` reaping, fd transfer on `take*()`, default signals on both
  spawn paths, the parked kill-wait; `IoError.closed`, `lineTooLong` raised.
- T13 The child handles on Windows (named pipes, the port, job objects).
- T14 The abort path: per-fiber `defer panicking`, `Panic.handler`, out of memory, every live child killed at both
  abort sites.
- T15 BYN6012 on `wasm32`.
- T16 R13: build the compiler and confirm the regenerated `bootstrap/` C contains no call into the fiber runtime and
  that no `run-c.sha256` line present after T4 changed; confirm how `src/sabk/` reports a program it cannot lower
  and that a `suspend` program gets that report.
- T17 Bounds: `docs/memory-leaks.md` rows, `src/driver/bounds.byn` blocks, `scripts/release/memory-gate.sh`. Measures
  the stack cache (Decision 1), the chunk default and the line size used in docs (Decision 4) against the bounds.
- T18 IDE rows P1–P4 end to end, and the P1 benchmark. Measures the stack size (Decision 1) and the kill-wait
  (Decision 4, P3).
- T19 `docs/DIAGNOSTICS.md` regenerated and checked, changelog, progress log.

### Phase 2 (after 0.5.0)
R15–R18c and IDE row P5: planned in *Phase 2 — Draft (owner review pending)* at the end of this file (T142), tasks
T200 onward in `027-tasks.md`.

### Phase 3
R19 and what phases 1 and 2 leave open: planned in *Phase 3 — Draft (owner review pending)* at the end of this file
(T143); tasks follow the owner's approval.

## Testing
- `diag/` cases, one per new diagnostic and one per changed message:
  `async-await-input`, `io-threaded-input`, `io-directive-unknown`, `spawn-outside-scope`,
  `spawn-collectall-lost-failure`, `scope-limit-zero`, `channel-capacity-zero`, `suspend-on-wasm32`,
  `spawn-ref-used-by-parent`, `spawn-ref-modified-by-sibling` (BYN3004 help), `task-returned-from-scope`,
  `channel-borrowed-item` (BYN3217), `channel-optional-item` (BYN2024), `start-untrusted-argument` (BYN2786),
  `provide-unknown-handler` (BYN6007 with `io`), `defer-failing-no-fails-help` (BYN2606), `defer-canceling-try`
  (BYN2601), `effect-start-undeclared` (BYN6002, R8b), `scope-cancel-definite-assignment`,
  `io-directive-duplicate` and `io-directive-in-library` (BYN1084; the second a directory case, as
  `tests/cases/diag/std-imports-package/` is), `io-evented-workers` (BYN6013), `spawn-readonly-borrow-mutated`
  (BYN3004 help), `spawn-borrows-nested-local` (BYN3002 help), `spawn-receiver-used-by-parent` (BYN3220 on
  `spawn obj.method()`), `spawn-ref-moved` (BYN3006 help), `defer-canceling-jump-out` (BYN2610's message),
  `suspend-on-wasm32-inferred` (BYN6012 through a private function; `suspend-on-wasm32` is the declared one).
  Added after the 2026-12-04 decisions: `cancel-source-copied` (must reject: `let s2 = src` on a `CancelSource` is
  BYN2780, the fix-it writes `src.share()`; L16), `spawn-block-operand` (a teaching diagnostic on `spawn { work() }`:
  `spawn` takes a call, write `spawn work()`; the next free 1xxx code, R14; L18) and `defer-failing-binding-cancel`
  (a note on `defer failing (e) { … }` in a function with `suspend`: it runs on failure only, not on cancel, and a
  bare `defer failing` covers both; the next free code, R14; L19).
- `parse/` cases: `scope-forms`, `spawn-expression`, `shield-forms`, `defer-canceling`, and
  `contextual-scope-spawn-shield-names` (existing identifiers named `scope`, `spawn`, `shield` still parse,
  including `return spawn` followed by a newline and the call statements `scope(x)` and `shield(x)`).
- `run/` cases, one per runtime feature, each row of the spec's acceptance criteria: `scope-return-cancels`,
  `scope-join-string`, `scope-collectall`, `scope-first-failure`, `scope-limit`, `scope-timeout`, `scope-until`,
  `cancel-catch-passes`, `cancel-defer-forms`, `cancel-source-two-scopes`, `cancel-source-after`, `shield-delays`,
  `shield-timeout`, `shield-nested`, `fiber-yield-interleave`, `fiber-sleep`, `channel-three-senders`,
  `channel-closed`, `stdin-read-message` (with `.stdin`), `stdin-readline-cap`, `child-stream-lines`,
  `child-line-too-long`, `child-drop-kills`, `child-signaled`, `child-sigpipe`, `child-stdin-closed`,
  `blocking-deadlock-panic`, `panic-kills-children`, `io-blocking-directive`. Added after the Neon review:
  `fiber-check-canceled` (a private function whose only suspend point is `Fiber.checkCanceled()` infers `suspend`,
  unwinds and runs its `defer canceling`; `Fiber.isCanceled()` before it returns `true` and does not unwind), `scope-limit-dynamic-trap`, `channel-capacity-dynamic-trap`, `read-max-dynamic-trap`,
  `scope-timeout-zero`, `scope-until-past`, `scope-timeout-and-until` (the earlier wins),
  `scope-failure-beats-timeout`, `scope-collectall-error-set` (a child failure leaves the scope, reaches only its
  `join()`), `scope-break-continue-try` (each exit cancels and waits), `scope-task-dropped`,
  `cancel-source-outer-and-inner` (the outer cancel continues outward), `cancel-source-attached-twice` (both scopes
  unwind), `cancel-source-returned-from-child` (the cell survives the child), `defer-shield-mid-cancel`,
  `defer-shield-grace-expires` (the next `defer` gets its own grace), `channel-cancel-parked`,
  `channel-sender-close`, `channel-streaming-bounded` (slot buffers freed on `receive`), `child-unique-result`
  (a `unique` result with `string` fields relocated), `child-error-payload` (an `IoError.signaled` from a child read
  after the arena is freed), `child-combined-read` (one reader, both pipes filling, no deadlock),
  `child-readline-invalid-utf8` (the next line still reads), `child-split-handles-after-wait`,
  `child-wait-pipes-closed-early` (a child that closes stdout and keeps running), `child-wait-grandchild-holds-pipe`,
  `child-directory-signals` (the fork path's default signals), `stdin-readline-then-readall`, `stdin-two-readers`,
  `blocking-sleep`, `oom-kills-children` (T14 confirms the `run/` harness can cap memory; if it cannot, a script
  test). Timing rows use `BAYAN_TEST_TIME_SCALE`.
- `scope-limit` is L062's proof (owner, 2026-12-04, R5-4), so its children must overlap: each child counts itself in
  `live` and `peak`, then calls `Fiber.yieldNow()` while counted, so a broken cap would let more than `n` run
  together; the counters are atomic or the case pins one worker (`Io.Evented(workers: 1)`, phase 1's only choice); a
  latch with a timeout holds every child until `n` are alive, and after the scope the case asserts `peak == n`, not
  only `peak <= n`. A latch that times out fails the case.
- `test` blocks under `Io.Simulated`: deterministic interleaving, virtual time for `Fiber.sleep` and deadlines,
  `Uptime.now()` on the virtual clock with `scope(until:)`, the all-parked panic, the refusal of `Io.start`
  (Decision 7), and `provide io: Io.Evented(workers: 1)`, nested.
- Script tests: a new `scripts/` `.test.sh` (the script part of `bash scripts/test.sh`) checks that stdin's file status flags (`fcntl F_GETFL`) are the same after the program
  exits, for a pipe and, where a pty is available, a terminal (R11).
- Memory bounds (rules 4, 6 and 8 of `docs/memory-leaks.md`): `bound: ` blocks in `src/driver/bounds.byn` for 10,000
  spawns under `limit: 8` and for a child streaming 100 MB through `readLine` and through `read(max:)`, measured
  with `scripts/release/peak-rss.sh`, added to the release gate and to `scripts/release/memory-gate.sh`. The bound
  numbers are set from T17's measurements and recorded in `docs/memory-leaks.md`.
- IDE rows P1–P4: end-to-end tests through `bayan run` and a built program, with a Bayān stand-in child for P2; the P1
  median from a separate unloaded benchmark.
- OS coverage: `.github/workflows/ci.yml`'s matrix (`ubuntu-latest`, `macos-latest`, `windows-latest`) runs every
  case above. The bound blocks are pending on Windows, as every `bound: ` block is (no `sh` or `ps`), so T13 adds one
  Windows child-streaming `run/` case with a fixed output size. Full runs, Windows runs and the benchmark go to wp1 or
  wlt1, never the working machine.
- `tests/cases/emit/run-c.sha256`: every existing line changes once, in T4 (Approach); after T4 new lines only, and
  T16 checks that no line present after T4 changed.

## Risks & mitigations
- A frame that suspends but was lowered without the cancel status would skip defers. Mitigation: the checker's
  `suspend` effect, declared or inferred (`Fiber.checkCanceled()` included), not a syntactic test, decides the
  lowering; T6 adds a `run/` case with a private function that suspends only through inference.
- Per-fiber state missed in the switch (`byn_panic_handlers`, `byn_context`, coverage counters, stdout buffer
  ownership). Mitigation: T3 lists every `_Thread_local` and file-level mutable in `runtime/bayan-rt.c` and records
  for each whether it is per-fiber or per-worker.
- A child-arena value escapes through a path Decision 5 did not name (a module-level `var`, an `Untrusted` wrapper).
  Mitigation: T6 lists every way a child can store outside its frame; any path not covered makes that child run in
  the parent's allocator.
- Adding `IoError` variants breaks exhaustive switches if spec 026 has not landed. Mitigation: 026 lands before T1
  (Tech / dependencies).
- Stdin read-ahead takes bytes a later blocking `readAll` expects. Mitigation: every stdin read drains the one
  read-ahead buffer first, on every OS; `stdin-readline-then-readall` mixes them.
- A child in its own process group that reads the terminal gets `SIGTTIN`. Mitigation: streamed children get piped
  stdin; the explain text says so.
- A parent killed by `SIGKILL` cannot kill its children on POSIX (Windows job objects with
  `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE` do). Mitigation: documented as outside R10, which names panics and out of
  memory.
- The fiber stack overflow is a plain crash, as on the thread stack today, and live children survive it on POSIX.
  Mitigation: the guard page makes it a crash, not corruption; an overflow handler is noted for phase 2.
- `Io.stdin.read(to:)` (suspending) and `readAll()` (blocking) look alike, and the blocking one stalls every fiber.
  Mitigation: the explain page of BYN6002 and the §15.1 text name the difference; a style note can follow later.
- Another plan claims BYN6009–6013, BYN1081–1084 or BYN3220 first. Mitigation: T1 adds them to
  `docs/diagnostics-allocated.txt` as `plan` rows, and `scripts/docs/check.sh` fails on a duplicate.
- The P1 10 ms median depends on `poll` wake-up latency and the stdout flush. Mitigation: T18 measures it on Linux,
  macOS and Windows; the stdin reads flush stdout first, as `read(to:)` does today.

## Needs decision
1. **`CancelSource` across a child arena** (finding 2). Answered by the owner on 2026-12-04 (L16): option (a),
   `CancelSource` is `unique` with `share()` over a reference-counted cell on the runtime heap, the count atomic
   (Decision 8). R6b and §13.3 say so; a copy is BYN2780 (`diag/cancel-source-copied`). Was: (b) copyable with a cell
   in `context.allocator` and children holding one run without an arena; (c) a cell never freed.
2. **Shape of the chunk reads** (finding 9). R11 names "the `read(into:)` shape spec 023 R14 accepted"
   (`docs/specs/027-concurrency/027-spec.md:144`, `docs/specs/023-spec-catch-up/023-spec.md:43`): a read into a
   buffer the caller owns, as `Io.stdin.read(to:)` now is (Q1326, `src/semantics/builtins.byn`). Decision 3's
   `read(max:) -> Untrusted<List<u8>>?` allocates every chunk instead, and the owner's 2026-11-27 answer asks for
   `Untrusted<…>` results, which a filled caller buffer does not carry.
   - (a) Caller-buffered suspending reads, `readSome(into: Span<u8>) -> i64` on `Io.stdin`, `ChildReader` and
     `Child` (the last also returning the `ChildStream`), with the buffer's bytes untrusted only by documentation.
     Honors R11's shape; no allocation per chunk; gives up `Untrusted` on chunk reads.
   - (b) Keep `read(max:)` allocating, record an owner amendment to R11, and state that a loop's chunks are freed per
     iteration only if the loop runs in a child (each request fiber's arena); the 100 MB streaming bound (T17)
     checks it.
   Recommended: (b), as the owner already chose `Untrusted` results for these reads. Meanwhile T11 and T12 build the
   runtime read on a caller buffer (`byn_io_read_stdin_some` already takes one, `runtime/bayan-rt.c:2848`), land
   `readLine(max:)` first, and land the chunk read's Bayān surface only after the answer.
   - (c) Neon's: `read(to: Untrusted<Span<u8>>) -> Untrusted<ReadOnlySpan<u8>>?`, the caller's buffer typed
     untrusted and the chunk a borrow of it; `Child` returns `(ChildStream, chunk)?`.
   **Answered (c) by the owner on 2026-12-06**, with a safety net: `isBorrow` gains an `.untrusted` case (T163),
   diag cases for a chunk escaping its buffer, aliasing the next read and crossing a `Channel` (T164), and a 100 MB
   streaming RSS bound in `main` and a long-lived child (T165). Surface: T162.

## Coverage check
| R | Covered by |
|---|---|
| R1 | Semantics (BYN6009, BYN3217 scope), Testing `spawn-outside-scope`; T4 |
| R2 | Decision 5 (relocation of results, error payloads, `unique` values; handle exemption); Semantics (flow, region: `ref` and read-only borrows, receivers, nested-block locals); Emitter (spawn thunk, scope exit on `return`/`break`/`continue`/`try`); Testing `scope-return-cancels`, `scope-join-string`, `spawn-ref-*`, `spawn-readonly-borrow-mutated`, `spawn-borrows-nested-local`, `scope-break-continue-try`, `child-unique-result`, `child-error-payload`; T5, T6 |
| R3 | Semantics (builtins, ownership, BYN6010, BYN3201 exemption, `.collectAll` error set); Data (`Task<T>` drop); Testing `scope-collectall`, `scope-collectall-error-set`, `scope-first-failure`, `scope-task-dropped`, `task-returned-from-scope`; T4, T6 |
| R4 | Semantics (BYN6011, dynamic trap); Runtime (cap on direct children alive, running or parked); Emitter (`spawn` at the cap is a suspend point); Testing `scope-limit` (children overlap: L062's proof shape), `scope-limit-zero`, `scope-limit-dynamic-trap`; T4, T6 |
| R5 | Runtime (timer heap, clock hook); Data (`DeadlineError`); Semantics (option precedence); Testing `scope-timeout`, `scope-until`, `scope-timeout-zero`, `scope-until-past`, `scope-timeout-and-until`, `scope-failure-beats-timeout`; T7 |
| R6 | Approach (cancel status at `suspend` calls only, target scope); Emitter (lctx, lowerstmt); Testing `cancel-catch-passes`, `cancel-defer-forms`, `defer-canceling-jump-out`; T6 |
| R6b | Decision 8 (list of attached scopes); Approach (target scope); Semantics (flow); Testing `cancel-source-*`, `cancel-source-copied`, `scope-cancel-definite-assignment`; T8 |
| R7 | Emitter (implicit shield on defers that reach a `suspend` call, lazy grace per `defer`); Testing `shield-*`, `defer-shield-mid-cancel`, `defer-shield-grace-expires`; T7 |
| R8 | Approach (`Fiber.checkCanceled()` is a suspend point); Data (`Fiber`, `isCanceled`); Testing `fiber-yield-interleave`, `fiber-sleep`, `fiber-check-canceled`; T7 |
| R8b | Semantics (effects: `Io.start`, `Child` drop); Data (`Io.start` with `suspend`); Testing `effect-start-undeclared`; T4, T12 |
| R9 | Decision 5 (slot buffers); Data (channels, `Sender.close`); Semantics (BYN3217, BYN2024, BYN6011); Testing `channel-*`; T9 |
| R10 | Decisions 2, 3, 4, 6; Runtime (spawn paths, `SIGCHLD` reaping, fd transfer, live-children list, both abort sites); Data (contracts); Testing `child-*`, `panic-kills-children`, `oom-kills-children`; T12, T13, T14 |
| R11 | Decision 3; Runtime (stdin buffer, waiter queue); Testing `stdin-*`, the flags script test; T11 — partial: the chunk read's shape waits on Needs decision 2 |
| R12 | Lexer and parser (`#:io`, BYN1082, BYN1083, BYN1084); Data (`Io` implementations, BYN6013); Runtime (`Io.Blocking`); Testing `blocking-deadlock-panic`, `blocking-sleep`, `io-blocking-directive`, `io-directive-*`, `io-evented-workers`; T2, T10 |
| R12b | Decision 7; Semantics (`bindContext`); Runtime (virtual clock, all-parked panic, nested `provide io:`); Testing `test` blocks under `Io.Simulated`; T10 |
| R12c | Runtime (per-fiber panic chain, both abort sites); Testing `panic-kills-children`, `oom-kills-children`; T14 |
| R13 | Approach (no fiber calls without a `suspend` function, the one T4 regeneration); Not touched; T16 |
| R14 | Data (codes with `// target:` comments); Spec and documents (explain pages per task); Testing (diag, run, bounds); T1, T17, T19 |
| R15 | Phase 2 section (draft, owner review pending); *Coverage check (phase 2)* |
| R16 | Phase 2 section (draft, owner review pending); *Coverage check (phase 2)* |
| R17 | Phase 2 section (draft, owner review pending); *Coverage check (phase 2)* |
| R18 | Phase 2 section (draft, owner review pending); *Coverage check (phase 2)* |
| R18b | Phase 2 section (draft, owner review pending); *Coverage check (phase 2)* |
| R18c | Phase 2 section (draft, owner review pending); *Coverage check (phase 2)* |
| R19 | Phase 3 section (draft, owner review pending); *Coverage check (phase 3)* |
| R20 | Semantics (effects, BYN6012); Driver (`cc.byn`); Testing `suspend-on-wasm32`; T15 |
| D6 (`async`/`await`) | Decision 10; Lexer and parser (BYN1081); Testing `async-await-input`; T2 |
| P1–P4 | Testing (IDE rows); T18 |

Gaps: R15–R19 and P5 are phase 2 and 3 work (phase 2 approved and phase 3 drafted below), as the spec's acceptance criteria say. In phase 1, R11's chunk
read is T162–T165 (Needs decision 2 answered (c) on 2026-12-06); everything else is covered.

## Review response (Neon, 2026-11-27)
1. fixed, then revised by the owner on 2026-12-04 (L15): `Fiber.checkCanceled()` uses `suspend`, cancel points are emitted only at `suspend` calls, and the `mayCancel` bit is dropped; `fiber-check-canceled`.
2. fixed: Needs decision 1 answered (a) on 2026-12-04 (L16): `unique` `CancelSource` with `share()`; `cancel-source-copied`.
3. fixed: Decision 8's cell keeps an intrusive list of attached scopes; `cancel-source-attached-twice`.
4. fixed: Decision 5 relocates results, error payloads and `unique` values, uses channel slot buffers freed on `receive`, and exempts `ref` runtime handles from the no-arena rule.
5. fixed: region rules for read-only spawn borrows (BYN3004, `src/semantics/codes.byn:485`) and nested-block locals (BYN3002, `src/semantics/codes.byn:483`), with diag cases.
6. fixed: `Io.start` has `suspend`; dropping a `Child` parks the fiber inside a shield for the bounded wait (Decision 4).
7. fixed: Decision 2 adds the `SIGCHLD` wake and per-pid `waitpid(WNOHANG)`, as `Io.run` already waits (`runtime/bayan-rt.c:4444`); `SIGCHLD` in the default-signal set on both spawn paths.
8. fixed: `take*()` moves the fd and `OVERLAPPED` into the split handle; `Child` closes only untaken pipes (Runtime).
9. answered: Needs decision 2 (c) on 2026-12-06 (owner): `read(to: Untrusted<Span<u8>>)`, with the safety net T163–T165; surface T162.
10. fixed: under `.collectAll` the scope's error set is the body's alone (Semantics, binder); `scope-collectall-error-set`.
11. fixed: `Uptime.now()`, deadlines and `Fiber.sleep` read the active `Io`'s clock hook, virtual under `Io.Simulated` (Runtime).
12. fixed: BYN1084 for `#:io` outside the entry file and for a duplicate, from the driver, with two diag cases.
13. fixed: out of memory already reaches `byn_panic_resume` (`runtime/bayan-rt.c:1413` calls `byn_panic`, `runtime/bayan-rt.c:107` resumes); the unhooked site was the panic-in-a-handler `abort()` at `runtime/bayan-rt.c:95`, now hooked beside `runtime/bayan-rt.c:127`; `oom-kills-children` added.
14. fixed: the implicit shield wraps only defers that reach a `suspend` call (was: `mayCancel` defers, dropped 2026-12-04), arms its grace lazily, resets it per `defer`; two `run/` cases.
15. fixed: one stdin read-ahead buffer on every OS, drained by every stdin read, and a FIFO waiter queue (Runtime).
16. fixed: `Io` implementations in Data / interfaces, BYN6013 for `workers:` other than 1, nested `provide io:` scoping and the `IsThreadAFiber()` guard (Runtime).
17. fixed: the Contracts list in Data / interfaces, `Sender<T>.close(move this)`, `Task<T>` drop.
18. fixed: option precedence (Semantics), cancel target scope (Approach), scope exit on `return`/`break`/`continue`/`try`, receiver borrows, `spawn` at the `limit:` cap as a suspend point (Emitter).
19. fixed: same-line `spawn` through the existing `breaksLine` (`src/parser/recover.byn:79`) and the `(…) {` lookahead through the existing `matchingClose` (`src/parser/stmts.byn:638`); parse cases extended.
20. fixed: `Io.Blocking` and `Io.Simulated` behaviors in Runtime; the fork path already calls `setpgid(0, 0)` (`runtime/bayan-rt.c:4213`) and is taken whenever `directory:` is given on any POSIX system, not only musl (`runtime/bayan-rt.c:4334`); it gains the signal reset.
21. fixed: spec 026 before T1; measurements moved to T17 and T18; explain pages land with their tasks; `byn_errors[]` rows are emitted for every built-in variant (`src/emitter/cprint/program.byn:37`), so T4 regenerates `bootstrap/` and `run-c.sha256` once and T16 checks fiber-free bootstrap C and no change after T4.
22. fixed: the missing `diag/` and `run/` cases added under Testing.
23. fixed: Decision 2 rejects only kqueue and epoll.
24. fixed: `// target:` comments for BYN1083, BYN1084, BYN6009–BYN6013 and BYN3220 in Semantics `codes.byn` and the diagnostics table.
25. fixed: Decision 1 names each ABI's callee-saved registers (AArch64 `d8`–`d15` included) and sizes the guard page with `sysconf(_SC_PAGESIZE)`.

## Phase 2 — Approved
Status: approved by the owner 2026-12-08 (T142 done), written the same day for T142
(`docs/handoffs/2026-12-07-ccc-027-p2-plan.md`). Covers R15, R16, R17, R18, R18b, R18c and P5. Builds on phase 1 as merged on `feat/027-effects` at 213dd77be6.
Line numbers are from that commit. Revised the same day for the Neon review
(`docs/handoffs/2026-12-08-027-p2-plan-neon-review.md`, H1–H8, M1–M7, L1–L5); the owner decisions it raised are
*Needs decision (phase 2)* 7–12. Revised again for the re-review (`…-neon-review-2.md`, H5, M2, NH1, NM1–NM3).

### Approach (phase 2)
Phase 2 runs the phase 1 scheduler on more than one thread. Each worker is one OS thread running `byn_sched_run`
(`runtime/bayan-rt.c:6014`) over its own ready queue, timer heap and event loop. Almost all of that state is already
`_Thread_local` (`byn_sched_head`, `byn_sched_timers`, `byn_loop_pfds`, `byn_fiber_cache`, lines 5242–5249, 5441–5448,
4950), so a second worker is a second thread, not a second design. What changes is everything that one worker could
treat as private and several workers share: cancel cells, channels, the live-children list, stdout, stdin's waiter
queue, the symbol table and a few process-wide globals (T206 lists them).

The central rule is that a fiber never moves (R15, L065). A fiber is pushed only onto the ready queue of the worker it
was placed on. When another worker must wake it (a channel item arrived, a cancel, a child ended, a lock was
released), that worker posts a message to the target worker's inbox and writes its wake pipe. The target worker drains
its inbox in `byn_sched_run` and pushes the fiber itself. Messages name a fiber by a 64-bit id, never by a pointer, so
a message that arrives after its fiber ended finds nothing and is dropped.

Placement is decided once, at `spawn`. A plain `spawn` child runs on its parent's worker: R2 lets it borrow the
parent's locals, which only works on the same thread, and design §5 says only channels, `.compute` scopes and `Arc`
cross threads. A child of `scope(workers: .compute)` goes to the least-loaded worker of a separate compute pool (R17).
The least-loaded rule for I/O workers needs work that arrives with no parent fiber; phase 2 has none besides `main`
(sockets are a separate spec), so the balancer exists in the runtime and is tested there, and Needs decision 1 asks
whether plain spawns should use it.

What crosses threads is checked at compile time. `ISendable` and `IShareable` are derived from a type's fields
(R16). The derivation reuses what phase 1 already computes for channel items: `itemHoldsBorrow`
(`src/semantics/region2.byn:2608`) and the relocation shape `t68Shape` (line 2658). A type is sendable when it holds
no borrow, can be relocated, and holds no handle bound to one worker. Every place where a value crosses (a channel
item, a `.compute` spawn's arguments and result, `Arc<T>`'s content) asks the derivation and reports the field path.

Locks follow one rule, checked by one pass: a value that must not live across a suspend point (a `Mutex` guard, a
borrow of `@threadLocal` data) is an error at each suspend call while it is alive (R18, R18b, L064). "Suspend call"
means what phase 1's emitter already uses for cancel points: `callSuspends` (`src/semantics/effects.byn:663`), plus the
statements that suspend on their own (`scope`'s exit, a `spawn` under `limit:`, the drop of a running `Child`, a
`defer` body that suspends).

Debug builds (`bayan build --mode debug`, which passes `-DBYN_DEBUG`, `src/driver/cc.byn:167`) add a watchdog thread
that reads per-worker counters and reports long runs, slow cancels and deadlocks (R18c). Safe and fast builds compile
none of it.

```cs
i32 handle(ref Sender<string> replies, Untrusted<string> left, Untrusted<string> right) uses suspend, alloc fails ChannelError {
    var lines: List<string>
    scope(workers: .compute, timeout: 30s) {
        let job = spawn diffLines(move left, move right)   // arguments must be ISendable
        lines = try job.join()                             // result relocated on this worker
    }
    for line in lines {
        try replies.send(line)
    }
    return lines.length
}
```

### Decisions (phase 2)
P1. **Worker threads and inboxes.** Chosen: one `byn_worker` record per worker thread, with its id, its inbox (a
    mutex-protected FIFO of message nodes; the lock is runtime-internal and never held across a switch), its wake pipe
    (an event on the completion port on Windows), its resident-fiber count and, in debug builds, its watchdog counters.
    Workers start lazily: worker 0 is the thread that runs `main`; another I/O worker starts the first time a fiber is
    placed on it, and a compute worker the first time a `.compute` child is. A program that never places work elsewhere
    runs one thread, as in phase 1. A fiber records its home worker; `byn_sched_push` pushes only onto the running
    worker's queue, and a wake from another worker goes through the inbox. Each fiber has at most one wake message in
    flight (a flag on the fiber), so an inbox holds at most one node per resident fiber plus one per pending cancel
    (memory-leaks rule 6).
    Workers belong to the `Io.Evented` value that started them, and are stopped with it. When its `provide io:` block
    ends (for `main`'s `Io`, when `main` returns, before the final flush), every fiber it placed has ended, because
    each scope waits for its children. The block then calls `byn_worker_stop`: it posts a stop message to each
    started I/O and compute worker of that `Io`, wakes it, joins its thread and frees its inbox and stack cache. A
    nested `provide io: Io.Evented(workers: 4) { … }` runs its block on the current thread, which is worker 0 of the
    inner set as in phase 1's nested `provide io:` (T95), and starts and joins its own workers 1–3 and its own compute
    pool. The abort path (a panic, P7) does not join: it kills the children and ends the process, as in phase 1.
    Rejected: work stealing, which moves fibers and breaks R15; one global run queue, for the same reason; detached
    worker threads left to process exit, which race the final flush and fail the ThreadSanitizer run (T260).
P2. **Placement.** Chosen: least-loaded means the fewest resident fibers (running, ready or parked), read from each
    worker's atomic count; ties go to the lowest id. Rejected: the shortest ready queue, which ignores parked fibers
    that will wake there. The count is a hint read without a lock; a stale read places one fiber on a busier worker,
    which costs time, not correctness.
P3. **Event loop per worker.** Chosen: keep phase 1's `poll(2)` loop and IOCP loop, one per worker. Each worker gets
    its own wake pipe (today one process-wide pair, `byn_loop_wake`, `runtime/bayan-rt.c:5450`). Rejected for phase 2:
    kqueue and epoll. Phase 1 Decision 2 deferred them to phase 2 because they pay off with many descriptors per
    worker; without sockets a worker still watches a handful. They land with the sockets spec. This reverses phase 1
    Decision 2 and the owner's 2026-12-02 decision (`027-spec.md`, *Phases*); the owner agreed (Needs decision 7 (a)).
P4. **Cross-worker cancellation.** Chosen: the `CancelSource` cell's flag becomes atomic, and its list of attached
    scopes gets a small runtime lock (`byn_cancel_cell`, `runtime/bayan-rt.h:994`). `src.cancel()` on any thread sets
    the flag, then, under the lock, cancels the attached scopes owned by its own worker directly and posts one message
    per other worker that owns one; the message holds a shared handle to the cell (`byn_cancel_source_share`), so the
    cell outlives it. The receiving worker walks the list again under the lock and cancels its own scopes. A scope is
    linked and unlinked by its owner under the same lock. Canceling a scope whose children live on other workers
    (a `.compute` scope) posts "cancel child `id` for scope `s`" to each child's worker; the child's id is looked up in
    that worker's resident table, so a child that already ended is skipped. This makes `CancelSource` sendable and
    shareable (R16). Rejected: a lock-free list, whose unlink races are not worth it for lists of one or two scopes.
P5. **Cross-worker channels.** Chosen: each `byn_channel` gets a runtime lock around its ring, counts and parked
    queues. Parked senders and the receiver are recorded as (worker, fiber id); a wake is a direct push on the same
    worker, else an inbox message. Relocation stays as phase 1 Decision 5 has it: the sender relocates the item into a
    slot buffer before taking the lock, the receiver relocates it out on its own thread after. Slot buffers come from
    the runtime heap (`malloc`), which is thread-safe.
P6. **`.compute` children and the allocators.** Chosen: a `.compute` child always runs in a child arena on its compute
    worker. At spawn, on the parent's worker, every moved argument is relocated into the new arena (the parent's
    allocator is not thread-safe, so the child must not resize or free into it). Read-only borrowed arguments are not
    copied: they must be `IShareable` and nothing allocates through a read-only borrow. When the child ends, it does
    not relocate its result: it posts its end with the arena, and the parent's worker relocates the result or error
    payload at `join()` (or drops it at scope exit) and then frees the arena. So the parent's allocator is touched only
    by the parent's thread. A `ref` argument is `ComputeRefArgument` (Needs decision 2 (a)). A `.compute` spawn of a method or a lambda is not
    lowered, as in phase 1: `t56LowerSpawn` panics on one (`src/emitter/lowerfiber.byn:182`); T234 still checks the
    receiver, so the check is ready when method thunks land (brief Questions).
P7. **Process-wide runtime state.** Chosen, per item of T206's inventory:
    - `byn_context` (`runtime/bayan-rt.c:1485`, a plain global today, saved per fiber by `byn_fiber_swap_state`)
      becomes `_Thread_local`.
    - `byn_sched_now` and `byn_sched_wait` (lines 5264, 5289, set by `byn_sched_set_clock`) become `_Thread_local`, so
      `provide io: Io.Simulated` on one worker does not change another's clock.
    - The live-children list `byn_children_live` (line 6083) is read by the abort path (`byn_kill_all_children`, line
      6413) and the signal forwarder (T166, T167), which can take no lock. It becomes a process-wide table of slots
      in chunks that are never freed; a slot holds the pid, a reaped flag and the program text truncated to 120 bytes
      (for T167's notice); a slot is claimed and released with atomic operations; readers in a signal handler see
      either a whole slot or an empty one. Each worker keeps its own list for reaping. Rejected: a lock (not
      async-signal-safe) and a pointer to the child record (freed while a handler may read it).
    - `SIGCHLD`'s handler writes one byte to the wake pipe of every started worker; each worker reaps only its own pids
      with `waitpid(pid, WNOHANG)`, as phase 1 does (T12), so no worker steals another's child.
    - The stdout buffer (`byn_out_buf`, line 294) is written under one lock per `print` and per flush, so one call's
      bytes are never split by another worker's.
    - Stdin's read-ahead buffer and FIFO waiter queue (T104) stay process-wide, under a lock; a waiter on another
      worker is woken through its inbox.
    - Coverage counters and `BYN_ALLOC_STATS` counters use relaxed atomic adds.
    - A panic on one worker sets a process-wide `aborting` flag first; a second worker that panics meanwhile waits
      for the abort instead of running its own handlers, so `byn_kill_all_children` and the abort run once (R12c).
P8. **`Symbol.intern` (R15).** Chosen: `byn_sym_intern` (line 2662) runs under one process-wide lock. `sym.text`
    (`byn_sym_text`) takes none: when `byn_sym_add` grows the arrays, the new ones are published with a release store
    and the old ones are kept until exit, so a reader holding the old pointer stays valid. The kept arrays total at most
    the final size again (rule 6). Literals are interned by `byn_sym_init` before any second worker starts. Rejected:
    a reader lock on `sym.text`, which is on hot paths.
P9. **`Io.Evented(workers:)` and the manifest (R15, R17).** Chosen: `Io.Evented(workers:, compute:, blocking:)`, each
    argument optional (decision 3 (a)); `builtins.byn` checks each named argument as an `i64` or a `WorkerCount`, not
    as two overload signatures, with `enum WorkerCount { perCore }` a new built-in. `.perCore` is
    `Rt.Internal.cpuCount` (`byn_rt_cpu_count`, line 3712). A constant `n` below 1 is BYN6011 (`CountBelowOne`,
    phase 1), a dynamic one traps. BYN6013 (`WorkersNotOne`) retires: its descriptor and page stay, marked retired in
    phase 2. `package.byn` gains `workers: Workers { io, compute, blocking }`, each `.perCore` or an integer of at least
    1 (defaults `.perCore`, `.perCore`, 64); `blocking` is read and checked now and used by phase 3. A library manifest
    (`kind: .lib`) with `workers:` is reported with `t10Invalid` (R12: a library never chooses an `Io`). A built program's
    `main` runs on `Io.Evented(workers: <io>)` with the manifest's sizes; `bayan run` and scripts keep
    `Io.Evented(workers: 1)` for I/O (design §2, P4), and their compute pool still has the manifest's (or default) size,
    so `.compute` works under `bayan run`. `#:io evented` keeps meaning one I/O worker. `provide io:` is bound today
    as a leading expression of its block until phase 1 lowers it (`src/semantics/binder3.byn:1166`, T95, T98); phase 2
    extends that lowering: `.perCore` calls `byn_rt_cpu_count`, an integer is evaluated once, a value below 1 traps
    with BYN6011's message, and the block starts and stops its worker set (P1). Rejected: a union type for
    `.perCore | n`, which needs a literal conversion rule nothing else uses. Code overrides `compute` and
    `blocking` with the manifest's names (Needs decision 3 (a), decided).
P10. **Sendable and shareable derivation (R16).** Chosen: one derivation in a new `src/semantics/sendable.byn`, memoized
    per type and cycle-safe with a `seen` list as `t6Find` (`src/semantics/conversions.byn`) is. It returns null or the
    field path and the offending type, for the message ("`Session` can't move to another thread: `Session.cache` is
    `Rc<UserCache>`", design §5).
    - `ISendable`: primitives, `string`, enums; a struct, tuple, union, `List<T>`, `Map<K, V>`, `T?` or `Untrusted<T>`
      whose parts are sendable and which `t68Shape` can relocate; `Sender<T>` when `T` is; `CancelSource`; `Arc<T>`
      when `T` is both sendable and shareable; `Atomic<T>`; `Mutex<T>` and `AsyncMutex<T>` when `T` is sendable; a
      function value only when it captures nothing; a type marked `@sendable because "…"`. Not sendable: any borrow
      (`Span<T>`, `ReadOnlySpan<T>`, text views, `dyn ref`, `ref` captures, `Task<T>`, guards), `Receiver<T>`, `Child`,
      `ChildStdin`, `ChildReader` (registered with one worker's event loop, design §5 "worker-bound I/O handles"), and
      borrows of `@threadLocal` data.
    - `IShareable`: a type with no unsynchronized mutation reachable through a read-only borrow. Every plain value whose
      parts are shareable; `Mutex<T>` and `AsyncMutex<T>` when `T` is sendable (a lock hands `T` to whichever thread
      holds it, so `T` must be able to live on any thread); `Atomic<T>`; `Arc<T>` when `T` is sendable and shareable;
      `Sender<T>` when `T` is sendable (its channel is locked, P5); `CancelSource` (its cell is atomic after P4); a
      read-only borrow (`ReadOnlySpan<T>`, a read-only parameter) of a shareable value. Not shareable: `Span<T>` and
      every other mutable borrow; `Receiver<T>`; the runtime handles whose read-only members mutate unsynchronized
      state (`Child` and the split handles); anything not sendable for a reason other than holding a borrow.
    - `Mutex(move value)` and `AsyncMutex(move value)` with a `T` that is not sendable are `NotSendable` at the call,
      with the field path, so no `Mutex<Child>` can be built and then shared (`diag/mutex-content-not-sendable`).
    - Relocation grows with the derivation. `t68Shape` (`src/semantics/region2.byn:2658`) and the emitter's
      `t68Relocate` (`src/emitter/cprint/fiber.byn:233`) return -1 today for `Untrusted<T>`, function values and every
      type they do not name. Phase 2 adds: `Untrusted<T>` has `T`'s shape; a function value that captures nothing is a
      code pointer, shape 0; `Mutex<T>`, `AsyncMutex<T>` and `Arc<T>` point to a block on the general heap (P13), shape
      0, as `CancelSource` is; `Atomic<T>` holds its value inline, shape 0; `Child`, `ChildStdin` and `ChildReader`
      (today -1, `.builtin` at `region2.byn:2668` names only `.sender` and `.receiver`) are pointers to runtime-heap
      state, shape 0, and a C pointer from spec 023 #17 will be too. A type marked `@sendable because` keeps the
      shape of its fields, and one with a field of shape -1 (an `Owned`) is `NotSendable` at the attribute, naming
      the field: the reason vouches for thread safety, not for relocation. `.receiver` and the child handles have
      shape 0 because the shape only says how to move a value between allocators; the derivation separately says
      they do not cross threads, and only `@sendable because` overrides that. BYN3221 retires
      (Needs decision 8 (a)), so these new shapes change no phase 1 case. `run/compute-untrusted-arg` (the Approach example's arguments) and a test block per new shape prove it.
    - `ISendable` replaces BYN3217 and BYN3221 at `Channel<T>.open` (R9: "phase 2's `ISendable` replaces the rule"):
      both retire, and their `diag/` cases (`channel-borrowed-item`, T164's `chunk-crosses-channel`) are re-recorded
      with the new code. Rejected: keeping BYN3217 beside the new code, which gives one rule two codes (phase 1
      Decision 10). Retiring three codes and re-recording phase 1 cases is decided (Needs decision 8 (a)).
P11. **`@sendable` (R16).** Chosen: `@sendable` on a type declaration is checked by `t11CheckAttributeList`
    (`src/semantics/compile.byn:1299`) beside `@positional`. That function tells only structs and tests apart today
    (`isStruct`, `isTest`, lines 1307–1315); it learns every nominal type declaration (`structDecl`, `unionDecl`,
    `enumDecl`, and `typeAliasDecl` when `distinct`), and `@sendable` on anything else is BYN1016
    (`.modifierNotAllowed`, `diag/sendable-on-function`). Bare, it asserts the derivation holds and reports the field
    path where it does not. With `because "…"` it makes the type sendable whatever thread-bound handles its fields hold
    (`Receiver<T>`, `Child`, `ChildStdin`, `ChildReader`, later C pointers); its fields must still hold no borrow and
    be relocatable (no `Owned<T>`, P10), since the reason vouches for thread safety only; an empty reason is
    BYN8001 (`missingBecause`), as for every `because` clause. On a type that is not public it is allowed and checked
    the same way. `@sendable because` is listed by `bayan audit` with the other bypasses (`t6Bypasses`,
    `src/driver/audit.byn:87`). The C handles R16 admits come from spec 023 #17 (`extern c`); until then the clause
    admits only the built-in non-sendable handles, and the `extern c` case is written when #17 lands (Tech /
    dependencies). `bayan audit` reads tokens only (`src/driver/audit.byn:1-2`: no parse, no package load, no
    checking), so listing `@sendable because` fits it (T229) but listing derived sendability does not: that needs the
    checker. The listing runs as `bayan audit --sendable`, which compiles the package behind the flag (Needs decision
    10 (a)); it prints every public type's sendability, sorted, and a change shows in the diff of two runs (Needs
    decision 4 (a)), as T230 has it.
P12. **`Mutex<T>` (R18).** Chosen: `Mutex(move value)` relocates `value` into the general heap (P13). `m.lock()`
    takes the OS lock (`pthread_mutex_t`, `SRWLOCK` on Windows) and returns a `unique` `MutexGuard<T>` that borrows `m`
    (§9.4 rule 8, as `Task<T>` borrows its scope), so the guard cannot be stored or returned past `m`. The lock is
    released when the guard is dropped at its block's end, or by the consuming method `g.unlock()` (declared
    `unlock(move this)`, design §6), as `Sender.close(move this)` is called `tx.close()`. No `Mutex.with` (R18). The
    constructor is `Mutex(move value)` (Appendix A's `T()` form). L064's proposed text writes `Mutex<i64>.new(0)`
    and the free call `unlock(move g)`, which would not bind; T154 rewrites its counterexample in this spelling
    (Needs decision 9 (a)). A `lock()` by the worker that already holds `m` panics, naming the mutex's declaration and the first lock's
    line, instead of hanging (D7's rule, "never a silent hang"). The guard reaches `T` through a `value` member, a `ref` to `T` for the guard's life (Needs decision 5 (a)).
P13. **Shared places allocate from the general heap.** Chosen: the content of a `Mutex<T>`, `AsyncMutex<T>`, `Arc<T>`
    and a `@threadLocal` variable lives in `byn_general` (`realloc`, thread-safe), never in a fiber's child arena or a
    request arena, because it outlives every fiber that touches it. Every value stored into such a place (by
    assignment or by a built-in collection method on it) is relocated into `byn_general` first, with phase 1 Decision
    5's walk; collections in it are bound to `byn_general` when relocated, so the first-growth binding
    (`l->alloc = byn_context`, `src/emitter/cprint/builtin.byn:212`) never picks up an arena. This is design §11's
    "`@threadLocal` data cannot hold references into the request arena", enforced by construction rather than by a
    region rule. Rejected: a region rule that rejects stores of arena values, which would reject almost every store
    from a request fiber.
P14. **`AsyncMutex<T>` (R18).** Chosen: `lock()` has `suspend` and parks the fiber in a FIFO queue when the mutex is
    held; it unwinds on cancel and leaves the queue. Its guard (`AsyncMutexGuard<T>`) may live across suspend points.
    Dropping the guard hands the mutex to the first waiter, waking it on its own worker. The queue and owner are under a
    runtime lock; the mutex is shareable. Rejected: an `AsyncMutex` that may be locked again by its holder (reentrant),
    which hides ordering bugs; a second `lock()` by the holding fiber panics as P12's does.
P15. **The suspend-point pass (R18, R18b).** Chosen: one pass in a new `src/semantics/heldacross.byn`, run after
    `analyzeEffects` so `callSuspends` is valid. It walks each function's flow and keeps two sets: guards alive (from
    `lock()` to their drop at block end or their move, `g.unlock()` included) and borrows of `@threadLocal` data
    alive (from the borrow to its last use, as the region pass computes it). At each suspend call, and at each
    `defer` body that suspends when it runs while one is alive, it reports every member. A guard of `AsyncMutex<T>` is
    not tracked. Rejected: two passes, one per rule, which would walk the flow twice for the same question.
P16. **`Arc<T>` and `Atomic<T>` (R18b).** Chosen: `Arc(move value)` relocates `value` into a block on the general heap
    with an atomic count; `arc.share()` makes another handle (D8, like `CancelSource`); the last drop runs `T`'s drop
    and frees the block, on whichever thread drops it, so `T` must be both `ISendable` and `IShareable`. `Arc<T>` is
    `unique` and gives read-only access only. `Atomic<T>` is `unique` too (a copy would be a second, independent
    cell) and holds `bool` or an integer type (another `T` is a 6xxx error); members `load()`, `store(_)`, `add(_)`
    (returns the old value), `exchange(_)` and `compareExchange(expect:, to:)` (returns whether it stored), all
    sequentially consistent. `with` is an expression keyword (spec §2), so it cannot be the label. T250 checks
    the names against the naming rules (BYN50xx, BYN51xx); `unique` and `compareExchange(expect:, to:)` are decided
    (Needs decision 11 (a)). Rejected: memory-order parameters, which the
    spec does not ask for and which are easy to misuse.
P17. **`@threadLocal` (R18b).** Chosen: `@threadLocal` marks a module-level `var`; each worker (I/O and compute) has
    its own copy, a C `_Thread_local`, initialized from the declaration's constant initializer when the worker starts
    (§4.2 "no runtime static initializers"). On a local, a field or a `let` it is BYN1016
    (`.modifierNotAllowed`). A borrow of it is not sendable and may not live across a suspend point (P15).
    Finding (T248's audit, done for this revision at 213dd77be6): Bayān has no module-level `var` today. A non-`const`
    top-level statement outside the entry module is BYN2015 (`.statementOutsideEntry`,
    `src/semantics/compile.byn:1998`); in the entry module it is a statement of the synthesized `main`
    (`mainStatements`, bound by `bindMain`, `src/semantics/binder.byn:1267`), so a top-level `var` is a local of
    `main`, not storage. §4.2's rule has nothing to check yet and `@threadLocal` has nothing to mark. Module storage
    comes first, and it is Needs decision 12 (a):
    - T263–T265 build it, restricted to what §4.2 admits: a top-level `var` declared `@threadLocal`,
      or of type `Atomic<T>` or `Mutex<T>`, is module storage in any module (a module member, found across modules,
      one C global each, constant initializer only); any other top-level `var` outside the entry module is
      `ModuleVarNotSynchronized` in place of BYN2015, and in the entry module stays a local of `main`. A module-level
      `Mutex<T>` cannot use `Mutex(move value)`'s heap block, which a C static initializer cannot allocate. Its block
      is static storage instead: a `byn_mutex` with `PTHREAD_MUTEX_INITIALIZER` (`SRWLOCK_INIT` on Windows) and the
      payload `T` initialized in place from a constant (`Mutex([])` for design §6's `buckets`), whose collections
      start bound to `byn_general` so their first growth never picks up an arena (P13). The handle points at that
      storage and its drop does nothing; module storage lives until exit. An initializer that is not
      `Mutex(<constant>)` is refused by the constant rule module `let`s already follow (§4.2). `Atomic<T>` is inline
      and static as it is; `@threadLocal` is a `_Thread_local` with a constant initializer. T265 checks the module
      `Mutex<T>` case.
P18. **Watchdog and detector (R18c).** Chosen: under `BYN_DEBUG`, when the program has `suspend`, a watchdog thread
    wakes every 10 ms and reads each worker's atomic counters: the running fiber's id, a switch count and the time of
    the last switch. It reports once per occurrence, on stderr:
    - a fiber that has run past 100 ms without a suspend point, naming the fiber and its spawn site (the name and
      location phase 1 keeps for the Blocking panic);
    - a cancel that has not finished after 1 s, naming the `defer` whose shield holds it (each `byn_shield` gets the
      `defer`'s file and line, `runtime/bayan-rt.h:971`);
    - a deadlock (Needs decision 6 (a)).
    The thresholds are provisional, measured in T258. The watchdog never stops the program. It is off under
    `Io.Simulated` (no wall time) and `Io.Blocking` (which panics on the deadlocks it can see, R12). Rejected: sampling
    the program counter, which is not portable and names C frames, not Bayān ones.

### Tech / dependencies (phase 2)
- Phase 1 is complete (T1–T141) and 0.5.0 has shipped. No new tool or library: `pthread_create`, `pthread_mutex_t`,
  C11 `_Thread_local` and the `__atomic` builtins (MSVC `Interlocked*`, as `byn_cancel_source_share` already uses) on
  POSIX; `CreateThread`, `SRWLOCK`, `PostQueuedCompletionStatus` on Windows. musl's `pthread` is enough.
- Spec 023 #17 (`extern c`) is needed only for the `@sendable because` C-handle case (P11); the rest of R16 does not
  wait on it.
- The phase 1 child-process work T162–T165 lands before phase 2: T164's `chunk-crosses-channel` case is re-recorded by
  P10.

### Changes by area (phase 2)
#### Spec and documents
- `docs/revisions/` — new revision, next free number at T202: §13 phase 2 (workers, sendable and shareable,
  `.compute`, locks, `Arc`, `Atomic`, `@threadLocal`, the debug watchdog), §4.2 (module-level `var`), §5.2 (`share()`
  for `Arc<T>`), §14 (`AsyncMutex.lock` has `suspend`), Appendix A rows — R15–R18c
- `docs/bayan-spec.md` §13.1 (line 1719's phase note, `Io.Evented(workers:)`), new §13.9 *Sending and sharing* and
  §13.10 *Locks and shared state*, §4.2 (line 705) — R15–R18b
- `docs/bayan-concurrency.md` §2, §5, §6 — point to §13; the P3 choice (poll per worker) — R15
- `docs/bayan-library-tiers.md` (line 82 marker interfaces, line 106 `std.fiber`) — phase 2 members and status — R16,
  R18, R18b
- `docs/memory-leaks.md` — rows for worker inboxes, per-worker stack caches (16 × workers), the compute pool, the
  child slot table, the kept symbol arrays, the watchdog thread; release-gate lines for T259's bounds — R15, R17
- `docs/diagnostics/` — a page per new code (Data / interfaces: `NotSendable`, `NotShareable`,
  `SendableContractBroken`, `GuardAcrossSuspend`, `ThreadLocalBorrowAcrossSuspend`, `AtomicTypeNotSupported`, and
  `ModuleVarNotSynchronized` and `ComputeRefArgument`), each landing with the
  task that makes its code live; BYN6013, BYN3217 and BYN3221 marked retired; `docs/DIAGNOSTICS.md` regenerated — R14
  (phase 1's rule for every new code)

#### Semantics
- `src/semantics/builtins.byn` — `WorkerCount`, `Io.Evented`'s optional `compute:` and `blocking:` (beside line 726), `Mutex<T>`,
  `MutexGuard<T>`, `AsyncMutex<T>`, `AsyncMutexGuard<T>`, `Arc<T>`, `Atomic<T>` with their members — R15, R18, R18b
- `src/semantics/types.byn` — the new built-in types — R18, R18b
- `src/semantics/conversions.byn` (`isUniqueHandle`, line 206) — guards and `Arc<T>` are `unique`; `unlock` consumes —
  R18, R18b
- `src/semantics/effects.byn` (line 457) — the BYN6013 check removed; BYN6011 on a constant `workers:`, `compute:` or
  `blocking:` below 1; `suspend` on `AsyncMutex.lock` — R15, R18
- `src/semantics/sendable.byn` (new) — P10's derivation — R16
- `src/semantics/region2.byn` (`checkChannelItems`, line 2709) — asks `sendable.byn` instead of `itemHoldsBorrow` and
  `t68Shape`; a guard borrows its mutex; `Arc<T>`'s content must be shareable — R16, R18, R18b
- `src/semantics/region2.byn` (`t68Shape`, line 2658) — the new shapes of P10's relocation bullet — R16, R17
- `src/semantics/binder2.byn` (`bindScopeOptions`, line 1339) — `workers: .compute`, accepted as `policy:` accepts
  `.collectAll` (`isCollectAll`, line 1283) — R17
- `src/semantics/region.byn` or `region2.byn` (T234 finds the spawn-argument walk before editing) — `.compute` spawn
  arguments sendable, read-only borrows shareable, result and error set sendable, `ref` is `ComputeRefArgument` (Needs decision 2 (a)) — R16, R17
- `src/semantics/heldacross.byn` (new) — P15's pass — R18, R18b
- `src/semantics/compile.byn` (`t11CheckAttributeList`, line 1299) — every nominal type declaration; `@sendable`,
  `@sendable because`, `@threadLocal` — R16, R18b
- `src/semantics/compile.byn` (the `globalStatement` case, line 1967) and `src/semantics/binder.byn` — module storage,
  (Needs decision 12 (a)) — R18b
- `src/semantics/manifest.byn` (`t10PackageFields`, line 522) — the `workers: Workers { io, compute, blocking }`
  block, read with `t10IsEnum` (line 690) and reported with `t10Invalid`; rejected in a `kind: .lib` manifest — R17
- `src/semantics/codes.byn` — the new codes with `// target: 6xxx concurrency` — R14

#### Emitter
- `src/emitter/lowerfiber.byn` (`t56LowerSpawn`, line 174; `t56LowerScope`, line 104) — a `.compute` scope's spawns
  call the compute placement; argument relocation into the child arena at spawn; result relocation at `join()` on the
  parent (P6) — R17
- `src/emitter/lowerstmt.byn` and `lowerexpr.byn` — `lock()`, guard drop and `unlock`; stores into shared places
  relocate into `byn_general` (P13) — R18, R18b
- `src/emitter/cprint/program.byn` (line 303, `byn_sched_spawn(bynh_main_fiber, NULL)`) — the worker sizes passed to
  the runtime before `byn_sched_run`; `@threadLocal` variables printed `_Thread_local` with a per-worker init — R15,
  R17, R18b
- `src/emitter/lowerfiber.byn` (`t76LowerShielded`, line 266) — a `defer` shield passes its file and line (P18) —
  R18c
- `src/emitter/cprint/fiber.byn` (`t68Relocate`, line 233) — the copy for each new shape (P10) — R16, R17
- `src/emitter/lowerstmt.byn` (`lowerProvide`, line 169, which lowers only `provide alloc:` today) — the `provide io:`
  lowering phase 1's T95 and T98 add gains `workers:`, `compute:`, `blocking:`, the trap below 1, and the worker start and stop (P1, P9) — R15

#### Runtime
- `runtime/bayan-rt.c`, `runtime/bayan-rt.h` — `byn_worker`, inboxes, lazy worker start, `byn_worker_stop`,
  placement, the resident table by fiber id, the home-worker check in debug builds (P1, P2) — R15
- `runtime/bayan-rt.c` — the P7 items, the P8 symbol table, per-worker wake pipes (P3) — R15
- `runtime/bayan-rt.c` (`byn_cancel_cell_cancel`, line 7427; `byn_scope_cancel`) — P4 — R15, R16
- `runtime/bayan-rt.c` (channels, from `byn_channel_open`) — P5 — R16
- `runtime/bayan-rt.c` — the compute pool, inline `.compute` under `Io.Blocking` and `Io.Simulated` — R17
- `runtime/bayan-rt.c` — `Mutex`, `AsyncMutex`, `Arc`, `Atomic` — R18, R18b
- `runtime/bayan-rt.c` — the watchdog thread and detector under `BYN_DEBUG` — R18c
- `runtime/bayan-rt.h` (`BYN_RUNTIME_VERSION`) — bumped once, by T217 after the last runtime ABI task;
  `src/driver/runtime.byn` regenerated

#### Driver and tooling
- `src/driver/audit.byn` (`t6Bypasses`, line 87) — `@sendable because` listed by construct name, from the tokens as
  every other bypass is — R16
- the sendability listing: `src/driver/audit.byn` with a compile step behind `--sendable`, printing a sorted listing (Needs
  decisions 10 (a) and 4 (a)) — R16
- `src/driver/build.byn` — the manifest's `workers` sizes reach the emitter — R17
- `src/driver/bounds.byn`, `scripts/release/memory-gate.sh` — T259's bound blocks — R15, R17

#### Not touched
- `bootstrap/` beyond its regeneration through `scripts/selfhost/land.sh`, which must still contain no fiber or
  thread call (R13); `src/sabk/`; `lib/std/`.

### Data / interfaces (phase 2)
```cs
// Io
public enum WorkerCount { perCore }
Io Io.Evented(workers: i64 | WorkerCount, compute: i64 | WorkerCount, blocking: i64 | WorkerCount)
// each argument optional; builtins.byn checks each named one as i64 or WorkerCount (not 2 overloads);
// an i64 below 1 is BYN6011 for a constant, a trap otherwise; WorkerCount is .perCore

// scope option
scope(workers: .compute, …) { … }           // the only value; other options as in phase 1

// std.fiber, sync types
public struct unique Mutex<T> { public MutexGuard<T> lock(this) }       // T: ISendable, else NotSendable at Mutex()
Mutex<T> Mutex(move T value) uses alloc
public struct unique MutexGuard<T> { public void unlock(move this) }    // borrows its Mutex; access is `.value` (Needs decision 5 (a))
public struct unique AsyncMutex<T> { public AsyncMutexGuard<T> lock(this) uses suspend }
AsyncMutex<T> AsyncMutex(move T value) uses alloc
public struct unique AsyncMutexGuard<T> { public void unlock(move this) }  // access is `.value`
public struct unique Arc<T> { public Arc<T> share(this) }             // T: ISendable and IShareable; read-only access is `.value`
Arc<T> Arc(move T value) uses alloc
public struct unique Atomic<T> {                                       // T: bool or an integer type
    public T load(this); public void store(this, T value); public T add(this, T value)
    public T exchange(this, T value); public bool compareExchange(this, expect: T old, to: T new)
}
Atomic<T> Atomic(T value)

// attributes
@sendable                       // on a type: the derivation must hold
@sendable because "…"           // on a type: sendable whatever handles its fields hold (no borrow, no Owned); listed by bayan audit
@threadLocal                    // on a module-level var: one copy per worker
```

```
// package.byn
workers: Workers {
    io: .perCore,         // or n >= 1
    compute: .perCore,
    blocking: 64,         // read now, used by phase 3
}
```

- Runtime ABI (new, `runtime/bayan-rt.h`): `byn_worker`; `byn_worker_start(int64_t io, int64_t compute, int64_t blocking)` and
  `byn_worker_stop()` for the innermost `Io.Evented`;
  `byn_sched_post(byn_worker*, uint64_t fiber_id, …)`; `byn_scope_spawn_compute` beside `byn_scope_spawn`;
  `byn_mutex`, `byn_async_mutex`, `byn_arc`; `byn_watchdog_start` under `BYN_DEBUG`. `byn_fiber` gains `home` and `id`;
  `byn_shield` gains `file` and `line`; `byn_cancel_cell.canceled` becomes atomic and the cell gains a lock.
- Contracts:
  - A fiber's `home` never changes; every resume runs on `home` (L065).
  - A message for a fiber id that is not resident is dropped.
  - A `.compute` child's arena is freed on the parent's worker, after relocation or drop of its result.
  - Every worker an `Io.Evented` started is joined before its `provide io:` block (or `main`) returns.
  - `Mutex` locks are taken and released on one thread, with no suspend point between (L064).
  - Watchdog lines (draft): ``watchdog: fiber `{name}` ({file}:{line}) has run {ms} ms on worker {k} without a suspend
    point``; ``watchdog: a cancel has waited {ms} ms on the `defer` at {file}:{line}``; ``deadlock: {n} fibers wait on
    each other: `{name}` ({file}:{line}) on `{operation}`, …``.
- Diagnostics: the next free codes in each area at T201, numbers not picked here. Draft messages; each lands with its
  page and `diag/` case.

| Name | Area | Draft message | R |
|---|---|---|---|
| NotSendable | 6xxx concurrency | `` `{0}` can't move to another thread: `{1}` is `{2}` `` (`{1}` the field path) | R16 |
| NotShareable | 6xxx concurrency | `` `{0}` can't be read from another thread: `{1}` is `{2}` `` | R16 |
| SendableContractBroken | 6xxx concurrency | `` `{0}` is marked `@sendable`, but `{1}` is `{2}` `` | R16 |
| GuardAcrossSuspend | 6xxx concurrency | `` the `Mutex` guard `{0}` is held across `{1}`, which suspends `` (help: `{0}.unlock()` first, or `AsyncMutex`) | R18 |
| ThreadLocalBorrowAcrossSuspend | 6xxx concurrency | `` the borrow of `@threadLocal` `{0}` is held across `{1}`, which suspends `` | R18b |
| AtomicTypeNotSupported | 6xxx concurrency | `` `Atomic<{0}>` holds `bool` or an integer type `` | R18b |
| ModuleVarNotSynchronized | 6xxx concurrency | `` module-level `var {0}` must be `Atomic<T>`, `Mutex<T>` or `@threadLocal` `` (Needs decision 12 (a)) | R18b |
| ComputeRefArgument | 6xxx concurrency | `` a `.compute` child cannot take `ref {0}` `` (Needs decision 2 (a)) | R16, R17 |

Reused: BYN6011 (`workers:` below 1), BYN8001 (empty `because`), BYN2770 and BYN1016 (`@threadLocal` and `@sendable`
misplaced), BYN3002 and BYN3003 (a guard escaping its mutex), BYN3006 (a guard used after `unlock`), `NotSendable`
(a `Mutex` or `AsyncMutex` of a non-sendable `T`),
`.typeMismatch` (`workers:` other than `.compute`), the manifest's invalid-field report. Retired: BYN6013, BYN3217,
BYN3221.

### Testing (phase 2)
- `diag/` cases: `mutex-guard-across-suspend` (L064's counterexample as T154 rewrites it), `mutex-guard-across-join`,
  `mutex-guard-across-scope`, `mutex-guard-defer-suspends` (a `defer` registered after the guard whose body suspends),
  `mutex-guard-indirect-suspend` (through a function value with `suspend`), `mutex-guard-escapes` (BYN3002),
  `mutex-guard-used-after-unlock` (BYN3006), `threadlocal-borrow-across-suspend`, `threadlocal-on-local`,
  `not-sendable-field-path` (two levels deep), `not-sendable-generic-item`, `not-sendable-receiver`,
  `not-sendable-child-handle`, `compute-argument-not-sendable`, `compute-borrow-not-shareable`,
  `compute-result-not-sendable`, `compute-ref-argument` (Needs decision 2 (a)), `arc-not-shareable`,
  `sendable-contract-broken`, `sendable-because-empty` (BYN8001), `sendable-on-function` (BYN1016),
  `mutex-content-not-sendable`, `atomic-type-not-supported`, `module-var-not-synchronized` (Needs decision 12 (a)), `io-evented-workers-zero` (BYN6011), `scope-workers-unknown` (`.typeMismatch`); re-recorded:
  `channel-borrowed-item`, `chunk-crosses-channel`, and every case that expected BYN3221 or BYN6013.
- `manifest/` cases: `workers-bad-value`, `workers-in-lib`.
- `run/` cases: `workers-four-main` (`Io.Evented(workers: 4)` runs and exits; with Needs decision 1 (a) workers
  1–3 never start, so it proves acceptance and a clean exit, and `worker-placement.c` and `worker-stop.c` prove the
  start and join), `workers-percore`, `io-evented-workers-dynamic-trap` (a computed 0), `io-evented-nested-workers`
  (a nested `provide io: Io.Evented(workers: 4)` with a `.compute` scope inside; its workers are joined at the
  block's end), `compute-untrusted-arg`,
  `compute-join-string` (a string built on a compute worker read intact after `join()`), `compute-cancel`
  (a scope's cancel reaches a compute child at its `Fiber.checkCanceled()`), `compute-first-failure`,
  `compute-collectall`, `compute-limit` (at most `n` alive), `compute-timeout`, `compute-under-blocking` (inline,
  in order), `cancel-source-across-workers` (a source sent to a compute child cancels the I/O scope),
  `channel-across-workers` (three compute senders, one receiver on worker 0, every item once),
  `async-mutex-across-sleep`, `async-mutex-cancel-waiting` (a parked `lock()` unwinds and leaves the queue),
  `mutex-compute-counter` (eight compute children add under one `Mutex`; the total is exact), `mutex-relock-panics`,
  `mutex-unlock-then-suspend` (L064's accepted form), `arc-shared-read`, `atomic-counter`, `threadlocal-per-worker`,
  `symbol-intern-workers` (compute children intern the same texts; equal ids), `stdout-lines-whole` (no `print` split by
  another worker's), `panic-two-workers` (one abort, children killed once), `mutex-store-survives-fiber` (P13).
- `test` blocks under `Io.Simulated`, as phase 1's `run/*.test` cases: `run/simulated-compute-inline.test`,
  `run/simulated-async-mutex-fifo.test`, `run/simulated-compute-virtual-time.test`.
- Compiler test blocks: `src/semantics/sendable.test.byn` (new; a block per row of P10 and per new shape),
  `src/semantics/builtins-027.test.byn` (the new built-ins bind), `src/semantics/manifest-t29.test.byn` (the
  `workers:` block).
- `cli/` cases: `tests/cases/cli/WorkersManifestTests/` (new): a built program and `bayan run` print their worker
  sizes on stderr when the debug runtime is asked to (`BAYAN_RT_TRACE_WORKERS=1`, a name proposed here), for a
  `package.byn` with `workers:`.
- Runtime C tests (`runtime/tests/`, the `runtime` part of `bash scripts/test.sh`): `fiber-stays-on-worker.c` (L065's
  proof: four workers, fibers woken across workers by channels, cancels, child exits and `AsyncMutex` hand-offs, each
  resume asserting `home`), `worker-placement.c` (least-loaded, ties to the lowest id), `worker-inbox.c` (a message for
  an ended fiber is dropped), `worker-stop.c` (every started worker joined; a nested set joined before the outer),
  `cancel-cell-threads.c`, `channel-threads.c`, `child-table-signal.c` (the abort and signal paths see children
  started on every worker), `stdin-waiters-threads.c` (stdin waiters on two workers woken in FIFO order),
  `symbol-intern-threads.c`, `lock-threads.c` (`Mutex` exclusion and the relock panic, `AsyncMutex` FIFO hand-off
  across workers, an `Arc` drop race), `watchdog.c` (the three reports on a clock hook, thresholds measured here).
- IDE row P5: `run/ide-p5-compute-diff.{byn,stdin,stdout}`, the P1 program with a request that writes two 10 MB files
  (generated, not checked in), diffs them in `scope(workers: .compute)` with a Bayān line diff that calls
  `Fiber.checkCanceled()` per row, while pings on stdin are answered; replies arrive before the diff's result. The
  median from `bench/programs/ide-compute-ping/main.byn`, an unloaded run on wp1 or wlt1, at most 10 ms.
- Memory bounds: `bound: ` blocks for 10,000 `.compute` spawns under `limit: 8`, and 100 MB through a channel from a
  compute child to worker 0; per-worker stack caches counted.
- Stress: the `run/` cases above repeated under `BAYAN_TEST_TIME_SCALE` and four workers on every OS in CI; runs on
  wp1 or wlt1 with ThreadSanitizer (`-fsanitize=thread`, Linux and macOS) over the runtime C tests.

### Risks & mitigations (phase 2)
- A process-wide global missed in T206 races silently. Mitigation: T206 lists every non-`_Thread_local` mutable in
  `runtime/bayan-rt.c` with a disposition; the ThreadSanitizer run covers the runtime C tests.
- A wake posted for a fiber that ended reaches freed memory. Mitigation: messages carry ids (P1); `worker-inbox.c`.
- A store into a shared place keeps a pointer into an arena (P13 missed a path). Mitigation: T246 lists every way a
  value reaches a shared place (assignment, compound assignment, collection methods, `ref` arguments to functions that
  store); a path not covered is rejected by the checker until it is.
- Two `Mutex` locks taken in opposite orders on two workers deadlock the threads. Not prevented (spec R18 asks only the
  suspend rule). Mitigation: the debug watchdog reports both workers as running without a suspend; the §13.10 text
  says to take locks in one order.
- A worker left running at exit races the final flush. Mitigation: `byn_worker_stop` joins every started worker
  (P1); `worker-stop.c` and `run/io-evented-nested-workers`.
- Lazy worker start makes the first `.compute` spawn slow. Mitigation: measured in P5's benchmark; a manifest option
  to start eagerly can follow.
- `@threadLocal` gives a compute child its compute worker's copy, which surprises a reader of the code. Mitigation:
  the §13.10 text and the explain page of `ThreadLocalBorrowAcrossSuspend` say so.
- Truncated program names in the T167 notice (P7). Mitigation: 120 bytes covers ordinary paths; the pid is exact.
- ThreadSanitizer does not understand the fiber switch. Mitigation: it runs over the cross-thread structures (cells,
  channels, inboxes, the child table) in C tests whose threads do not switch fibers; the fiber paths get the debug
  home check.

### Needs decision (phase 2)
1. **Where a plain `spawn` runs.** R15 says "new work goes to the least-loaded worker" and design §2 applies it to
   accepted connections; phase 2 has no sockets.
   - (a) A plain `spawn` child stays on its parent's worker; the least-loaded rule applies to work with no parent
     fiber (accepted connections, with the sockets spec) and to `.compute`. Children may keep borrowing parent locals
     (R2) with no new rule.
   - (b) A plain `spawn` whose arguments are all sendable and which borrows nothing goes to the least-loaded I/O worker.
     Uses the I/O workers without sockets, but changes R2's model (a child's `@threadLocal` copy depends on where it
     landed) and makes `.compute`'s check implicit.
   Most conservative and recommended: (a). The plan is written for (a); `.perCore` I/O workers beyond the first idle
   until the sockets spec.
   **Decided 2026-12-08 (owner): (a).**
2. **`ref` arguments into `.compute`.** R16 covers values (sendable) and read-only borrows (shareable) and is silent on
   `ref`. (a) Reject (`ComputeRefArgument`); (b) allow when the referent is `ISendable`: R2 already makes the child's
   `ref` exclusive while it lives. Most conservative and recommended for phase 2: (a); (b) can follow without breaking
   code.
   **Decided 2026-12-08 (owner): (a).**
3. **Overriding `compute` and `blocking` in code.** R17: "code may override any (`Io.Evented(workers: n)` overrides
   `io`)", with no spelling for the other two. (a) `Io.Evented(workers:, compute:, blocking:)` with the manifest's
   names; (b) no code override in phase 2, the manifest only. Most conservative: (b) meanwhile; recommended: (a).
   **Decided 2026-12-08 (owner): (a).**
4. **What `bayan audit` compares sendability against.** R16 asks for "every change in a public type's sendability";
   there is no API baseline today. (a) `bayan audit` prints every public type's sendability, sorted, and a change shows
   in the diff of two runs (no new file); (b) a checked-in baseline file that `bayan audit` compares and
   `bayan audit --write` updates. Most conservative: (a); recommended: (a) now, (b) with a later API-diff spec.
   **Decided 2026-12-08 (owner): (a).**
5. **How a guard reaches its value.** Design §6 writes `map[key]` and `map.size` on a guard, which needs member and
   index forwarding from `MutexGuard<T>` to `T`, a rule nothing else has. (a) A `value` member, a `ref` to `T` for the
   guard's life (`map.value[key]`); (b) forwarding as design §6 writes it. Most conservative: (a). The same choice
   applies to `AsyncMutexGuard<T>` and to `Arc<T>`'s read-only access.
   **Decided 2026-12-08 (owner): (a).**
6. **Deadlock detector scope (R18c).** "A scope whose fibers are all parked on each other": a fiber parked on a
   channel waits for whoever holds the other end, which the runtime cannot see. (a) Report a scope tree whose fibers
   are all parked on `join()`, scope exits or `AsyncMutex` locks held inside the tree, and the whole program when every
   fiber is parked on internal waits with no timer, descriptor or child pending (no false reports); (b) also track
   channel-end holders per fiber for partial channel deadlocks. Most conservative and recommended: (a).
   **Decided 2026-12-08 (owner): (a).**
7. **kqueue and epoll (P3).** Phase 1 Decision 2 and the owner's 2026-12-02 decision put them in phase 2. (a) Keep
   `poll` per worker in phase 2 and ship kqueue and epoll with the sockets spec; (b) build them in phase 2 as decided.
   Most conservative: (b), the standing decision; recommended: (a), since without sockets a worker watches a handful
   of descriptors. The plan is written for (a); under (b) a runtime task per backend joins T207–T215.
   **Decided 2026-12-08 (owner): (a), agree with P3: one poll/IOCP loop per worker, kqueue and epoll
   deferred to the sockets spec.**
8. **Retiring BYN6013, BYN3217 and BYN3221 (P9, P10).** (a) Retire all three and re-record phase 1's cases (T164's
   `chunk-crosses-channel` included); (b) keep BYN3217 as the borrow-specific code beside `NotSendable`. Most
   conservative and recommended: (a), as R9 says `ISendable` replaces the rule and phase 1 Decision 10 gives one rule
   one code.
   **Decided 2026-12-08 (owner): (a), agree: retire BYN6013, BYN3217 and BYN3221.**
9. **The `Mutex` and guard spelling, and L064's text (P12).** (a) `Mutex(move value)` and the method `g.unlock()`,
   with L064's counterexample rewritten to match (T154); (b) keep L064 as written and add `Mutex<T>.new` and a free
   `unlock(move g)`. Most conservative and recommended: (a): Appendix A's `T()` form and `Sender.close(move this)`.
   **Decided 2026-12-08 (owner): (a), `Mutex(move value)` and `g.unlock()`.**
10. **Where the sendability listing runs (P11).** `bayan audit` reads tokens only. (a) `bayan audit --sendable`
    compiles the package and lists public types, failing with the compiler's diagnostics when it does not compile;
    (b) `bayan check` prints the listing; (c) no listing in phase 2. Most conservative: (c); recommended: (a), which
    leaves plain `bayan audit` token-only and fast.
    **Decided 2026-12-08 (owner): (a), `bayan audit --sendable` compiling behind a flag.**
11. **`Atomic<T>`'s shape (P16).** (a) `unique`, and `compareExchange(expect:, to:)`; (b) copyable, or another label.
    Most conservative and recommended: (a); `with` is a keyword, and a copyable `Atomic<T>` would copy the cell.
    **Decided 2026-12-08 (owner): (a), `unique` `Atomic<T>` with `compareExchange(expect:, to:)`.**
12. **Module-level storage (P17).** Bayān has none (P17's finding). (a) Build it in phase 2, restricted to
    `@threadLocal`, `Atomic<T>` and `Mutex<T>` top-level `var`s (T263–T265), with §4.2's rule as
    `ModuleVarNotSynchronized`; (b) move `@threadLocal` and §4.2's rule to their own spec; R18b keeps `Arc<T>` and
    `Atomic<T>` in phase 2. Most conservative: (b); recommended: (a) if `@threadLocal` must ship with phase 2.
    **Decided 2026-12-08 (owner): (a), module-level `var` storage as prerequisite tasks T263–T265.**

### Coverage check (phase 2)
| R | Covered by |
|---|---|
| R15 | Approach; P1, P2, P3, P7, P8, P9; Runtime; Testing `workers-*`, `io-evented-*`, `symbol-intern-workers`, `fiber-stays-on-worker.c` (L065), `worker-placement.c`, `worker-stop.c`; T206–T223, T259, T260, T266, T267, T268, T272, T293, T294, T296; L065 proof T157 — kqueue/epoll deferred (Needs decision 7 (a)) |
| R16 | P4, P5, P10, P11; Semantics `sendable.byn`, `region2.byn`; Emitter `t68Relocate`; Driver `audit.byn`; Testing `not-sendable-*`, `compute-*-not-*`, `sendable-*`, `mutex-content-not-sendable`, `compute-untrusted-arg`, `cancel-source-across-workers`, `channel-across-workers`; T211, T212, T224–T232, T234, T270, T271, T274, T278, T280, T282–T284 — partial: the C-handle case waits on spec 023 #17 |
| R17 | P6, P9; Semantics `bindScopeOptions`, `manifest.byn`; Emitter `lowerfiber.byn`; Testing `compute-*`, `simulated-compute-*`, `WorkersManifestTests`; T220, T221, T233–T238, T259, T267, T269–T272, T281, T284, T295, T296 |
| R18 | P12, P14, P15; Testing `mutex-*`, `async-mutex-*`, `lock-threads.c`; T241–T247, T273, T274, T279, T285, T286; L064 proof `diag/mutex-guard-across-suspend` (T155) |
| R18b | P13, P15, P16, P17; Testing `arc-*`, `atomic-*`, `threadlocal-*`, `module-var-not-synchronized`; T246, T248–T254, T263–T265, T274–T276, T279, T282, T286–T292 |
| R18c | P18; Testing `watchdog.c`; T255–T258 |
| P5 | Testing `ide-p5-compute-diff`, the benchmark; T239, T240 |
| R14 (new codes) | Data / interfaces; T201, T219, T226, T261, T277, T294; the pages land in T231, T244, T283, T284, T288, T289, T290 |

Gaps: none beyond the partial row for R16 (the C-handle case), which waits on spec 023 #17.

## Phase 3 — Draft (owner review pending)
Status: draft for T143, written 2026-12-11 (`docs/handoffs/2026-12-11-2000-ccc-027-p3-plan.md`). Covers R19 and what
phases 1 and 2 leave open: R16's C-handle case (phase 2's partial row), R17's `blocking` size (read and checked only,
P9), and the phase 3 parts of R8b, R12c, R13, R14, R18 and R20 that `@blocking` calls and C callbacks touch. Builds on
spec 023 #17 (`extern c`, row 17 *Complete* in `023-spec.md`), §18.1 rules 1, 4 and 18 (stateless callbacks, 0.5.2) and
phase 2 as it stands on `dev`. Line numbers are from `dev` at 3fb514c44. The owner decisions it needs are
*Phase 3 — Open questions* 1–5; the plan is written for the option marked conservative in each. **Owner answered
2026-12-11** (*Phase 3 — Answers*, after the open questions); where an answer differs from the conservative option,
the answer wins over the text above it.

### Approach (phase 3)
Phase 3 adds one runtime pool and two emitter hooks. A call to an extern marked `@blocking` does not run on the
worker: the extern's Bayān-side wrapper (`t6ExternWrapper`, `src/emitter/cprint/program.byn:232`) packs the arguments
into a frame on the calling fiber's stack, hands the frame to a thread of the blocking pool, and parks the fiber. The
pool thread calls the C symbol and wakes the fiber on its home worker (`byn_sched_wake_at`,
`runtime/bayan-rt.c:7446`, so L065 holds). The fiber's stack, and every pointer and `out` slot in the frame, stay valid
because a parked fiber keeps its stack (phase 1 Approach). The NULL checks the wrapper makes today (Q1341) run after
the wake, on the fiber.

The pool is the `blocking` size phase 2 already reads: `byn_worker_set.blocking` (`runtime/bayan-rt.c:7319`, "recorded
for phase 3", `runtime/bayan-rt.h:893`), set from `package.byn` `workers.blocking` (`src/semantics/manifest.byn:99`,
default 64) or `Io.Evented(blocking:)` (`src/semantics/builtins.byn:759`). When all of its threads are in C, a caller
parks in a FIFO queue (R19).

Cancellation never unwinds across C frames (R19). While its C call runs the fiber cannot leave: the C code holds
pointers into its stack. So the park is not a cancel point while the call is in C. A cancel, a deadline or a `defer`
grace that expires meanwhile is acted on when the call returns, at the cancel check that follows every suspend call
(phase 1 Approach). A fiber still queued for a pool thread has no C frame yet, and a cancel takes it out of the queue
as any parked fiber.

The second hook is the callback thunk (`t7CallbackThunk`, `src/emitter/cprint/types.byn:379`), which every C callback
goes through (§18.1 rule 4). When C calls back onto a fiber, the thunk switches to the thread stack before it runs the
Bayān function (R19, §18), and it cuts the panic chain so that a panic in the callback aborts instead of `longjmp`ing
across C frames (R19, R12c). A callback cannot suspend (§18.1 rule 1, BYN2888), so no cancel point is ever inside C
frames; that rule already holds and phase 3 only tests it.

`bayan audit` gains the listing R19 asks for, and the R16 C-handle case that phase 2 left pending
(`tests/cases/diag/sendable-because-c-handle.pending`) is finished, because the pointer types it needs exist now.

Order: the spec revision; the `@blocking` flag, effect and argument checks; the pool; the wrapper lowering; the
callback thunk; the audit listing; the R16 C-handle case; bounds, cases and the IDE-shaped run case.

```cs
extern c {
    @blocking c_long read(c_int fd, u8* buffer, c_size count)   // inotify: waits until a file changes
}

i64 nextChange(c_int watch, Span<u8> buffer) uses suspend {
    unsafe because "watch is the inotify descriptor this module opened" {
        let c_long n = read(watch, buffer.pointer, c_size(buffer.length))   // the fiber parks; the worker serves pings
        return i64(n)
    }
}
```

### Decisions (phase 3)
B1. **The flag.** Chosen: `@blocking` is accepted today and dropped (`src/semantics/compile.byn:1740`, `continue`);
    it is recorded on the extern function instead, in a table keyed as `externCNames` is (`declKey`), so the checker
    and the emitter can read it. Its placement rules stay as built: only on an `extern c` function (line 1722), bare
    (line 1731), both BYN1016.
B2. **Effect of a `@blocking` call.** Chosen: the call has `suspend` (Open question 1, conservative). `callSuspends`
    (`src/semantics/effects.byn:687`) and `analyzeEffects` treat a call to a `@blocking` extern as a suspend call, so a
    private caller infers `suspend`, a public one declares it (BYN6002), a function that reaches one on `wasm32` is
    BYN6012 (R20), and phase 2's held-across pass reports a `Mutex` guard alive across it (BYN6020, R18), which is the
    right report: an OS lock held while the fiber parks. The call is a cancel point after it returns (B4).
B3. **The pool.** Chosen: one pool per worker set, beside its I/O and compute workers (`byn_worker_set`,
    `runtime/bayan-rt.c:7316`). Threads start lazily, one per call in flight up to `blocking`, and stay until the set
    stops (Open question 4, conservative); `byn_worker_stop` (line 7582) joins them after every fiber of the set has
    ended, so no call is in flight then. A request is the fiber's frame and a node in a FIFO queue under a
    runtime lock; a fiber has at most one request, so the queue holds at most one node per parked fiber (memory-leaks
    rule 6). A pool thread is not a worker: it runs no fibers, its `byn_context` is `byn_general` (the
    `_Thread_local` default, line 1607) and its panic chain is empty. Pool threads are created with an explicit
    stack size, 8 MiB reserved (POSIX `pthread_attr_setstacksize`, Windows `CreateThread`'s reserve), because macOS
    gives a secondary thread 512 KiB and C libraries are written for a main-thread stack; provisional, measured in
    the bounds task. The wake is `byn_sched_wake_at` on the fiber's home worker (P1's inbox), on Windows through the
    port as phase 2 posts. Rejected: one process-wide pool, which a nested `provide io:` set could not stop and join
    (P1's rule); a pool that grows past `blocking`, which R19 forbids.
B4. **Cancellation, deadlines and grace.** Chosen: the wait for a pool thread is a cancel point; the wait for the C
    call to return is not (Approach). On return the wrapper runs its NULL checks, then the cancel check: a pending
    cancel unwinds from there, the call's result dropped. A `scope(timeout:)` or `until:` that expires during the call
    fails the scope after the call returns (R5's ordering unchanged); a `defer` whose 5 s grace expires during the call
    abandons the rest of its body after the call returns (R7). The §13 text says that a deadline cannot bound a C call,
    and a caller that needs one uses a C API with a timeout. Rejected: unwinding the fiber and leaving the C call
    running, which would free the stack the C code writes into.
B5. **`Io.Blocking`, `Io.Simulated` and no scheduler.** Chosen: the `@blocking` call runs inline on the calling thread,
    as `.compute` children run inline there (R17): under `Io.Blocking`, under `Io.Simulated` (whose virtual clock does
    not advance during it), and on any thread that is not a worker with a running set (a pool thread calling a
    `@blocking` extern from a callback, B6). The wrapper decides at run time, so one C body serves every `Io`.
B6. **Callbacks onto a fiber (R19, §18).** Chosen: the thunk asks whether it runs on a fiber (`byn_fiber_now`,
    `runtime/bayan-rt.c:5855`, is non-NULL). If it does, it stores the call (thunk, arguments, result slot) in a
    per-worker request and switches to the worker's thread context, which is parked in `byn_sched_run`
    (line 7815). The scheduler loop checks for the request each time it regains control, runs the callback on the
    thread stack, and switches straight back to the same fiber, running no other fiber in between, so the C frames on
    the fiber's stack see a plain function call. A callback that arrives already on a thread stack (a nested callback,
    a pool thread, worker 0 outside any fiber) is called directly. One mechanism on POSIX and Windows (the Fibers API
    has no portable way to run a function on another fiber's stack). Rejected: running the callback below the
    scheduler's saved stack pointer, which needs per-ABI assembly and has no Windows counterpart; a separate
    per-worker callback stack, which the spec's "thread stack" does not name.
B7. **A panic in a callback aborts (R19, R12c).** Chosen: the thunk saves `byn_panic_handlers` and sets it to NULL
    for the callback's run, restoring it on return. `defer panicking` handlers registered inside the callback still
    run (they link above the NULL); when the chain reaches the NULL, `byn_panic_resume` (line 225) takes the abort path:
    the callback registry closes, every live child is killed, `Panic.handler` runs, stdout is flushed and the process
    aborts. No `longjmp` crosses a C frame. Handlers registered by the fiber below the C frames do not run; the §13.8
    and §18 text say so.
B8. **Arguments of a `@blocking` call cross threads (R16, R19).** Chosen (Open question 2, conservative): each
    pointer argument's pointee must be sendable; a primitive C value and a pointer to a primitive or to a `@cLayout`
    struct whose fields are sendable pass. An opaque `extern c` struct (`isOpaqueStruct`,
    `src/semantics/typeresolve.byn:302`) is not sendable unless it is marked `@sendable because "…"`, which
    `t11CheckAttributeList` (`src/semantics/compile.byn`, `isStruct` at line 1501, which excludes extern structs today)
    learns to accept on it. A refused argument is BYN6017 (`NotSendable`) at the argument, naming the extern, with a
    help line that points to `@sendable because`. The same attribute is design §8.6's "the connection must then be
    `@sendable because` SQLite runs in serialized mode", and `bayan audit` lists it with the other bypasses (P11).
B9. **R16's C-handle case.** Chosen: `t68Shape` (`src/semantics/region2.byn`) gives `T*` and `T*?` shape 0, as P10
    names ("a C pointer from spec 023 #17 will be too"), so a type with a pointer field relocates by moving the
    pointer. `sendable.byn`'s walk (`t224Walk`) treats a pointer as not sendable unless its pointee is vouched (B8) or
    the enclosing type carries `@sendable because` (`t224Vouched`, line 155). The pending case
    `diag/sendable-because-c-handle` is run again: if BYN1067 refuses its `sqlite3* handle` field in a plain struct
    (§18: a pointer field only in a `struct unique` with `dispose(move this)` or a `@cLayout` struct), the case is
    rewritten to the allowed form before its pending marker is removed; its expected output (no diagnostic) is P11's.
B10. **The audit listing (R19).** Chosen: `t6Bypasses` (`src/driver/audit.byn:126`) lists each `extern` keyword with
    no reason today. It gains one row per function of an `extern c` block that has neither `@blocking` nor the
    non-blocking note, read from tokens as every other row is (the audit does not parse, `audit.byn:1-2`). The note's
    spelling is Open question 3; under its conservative option there is no note and every unmarked extern function is
    listed.
B11. **Watchdog and inline externs (R18c, design R6).** Chosen (Open question 5, conservative): nothing in phase 3. A
    fiber stalled in an unmarked extern is already reported by P18's watchdog as running without a suspend point,
    named by its spawn site.

### Tech / dependencies (phase 3)
- Phase 2 complete (T262), including the held-across pass (T243, `src/semantics/heldacross.byn`, not on `dev` yet),
  which B2 relies on for R18.
- Spec 023 #17 is complete except `comptime CImport` (`023-spec.md` row 17), which phase 3 does not need. §18.1's
  registry (rules 2, 3, 5–17, 19–24) is not built; phase 3 needs none of it. When it lands, a keyed callback reached
  on a pool thread panics `callback on a foreign thread` by its rule 13, since its slot belongs to a worker.
- No new tool or library: `pthread_create` with `pthread_attr_setstacksize`, the phase 2 locks and atomics; Windows
  `CreateThread` and `PostQueuedCompletionStatus`.

### Changes by area (phase 3)
#### Spec and documents
- `docs/revisions/` — new revision, next free number at its task: §13 (a new §13.11 *Blocking C calls*: the pool, its
  size, parking, B4's cancel rule), §13's opening paragraph (line 1767, "phase 3, with their own revision"),
  §14's `suspend` row (a `@blocking` call, Open question 1), §18 (the `@blocking` bullet, B6's switch, B7's abort,
  `@sendable because` on an opaque extern struct), §19.3 (line 2979) and §21.2's `bayan audit` row (line 3132), Appendix A — R19, R16
- `docs/bayan-concurrency.md` §7 — points to §13.11 — R19
- `docs/memory-leaks.md` — rows for pool threads (`blocking` × 8 MiB reserved), the request queue (one node per parked
  fiber) and the per-worker callback request; release-gate lines for the bound blocks below — R14
- `docs/diagnostics/BYN6017.md`, `BYN6002.md`, `BYN6012.md`, `BYN6020.md` — a `@blocking` example each; `BYN1016.md`
  — `@sendable` on an opaque extern struct is no longer refused — R14
- `docs/specs/023-spec-catch-up/023-spec.md` row 17 — note that `@blocking` runs on the pool (spec 027 phase 3)

#### Semantics
- `src/semantics/compile.byn` (line 1740) — record `@blocking` (B1); `t11CheckAttributeList` accepts `@sendable because`
  on an opaque extern struct (B8), and the non-blocking note if Open question 3 adds one
- `src/semantics/effects.byn` (`callSuspends`, line 687; `analyzeEffects`) — a `@blocking` call suspends (B2) — R19,
  R8b, R20
- `src/semantics/calls.byn` (line 959, the extern call) — each argument of a `@blocking` call checked with
  `sendableCheck` (B8) — R19, R16
- `src/semantics/sendable.byn` (`t224Walk`, `t224Vouched`) and `src/semantics/region2.byn` (`t68Shape`) — pointers
  (B8, B9) — R16

#### Emitter
- `src/emitter/cprint/program.byn` (`t6ExternWrapper`, line 232) — for a `@blocking` extern: an argument frame, a
  thunk `bynh_blk_<fn>` (named here) run on the pool thread, the call through the runtime, then today's NULL checks
  and the cancel check; the wrapper takes the C shape of a suspending function (phase 1 Approach) — R19
- `src/emitter/cprint/types.byn` (`t7CallbackThunk`, line 379) — the thread-stack switch and the panic barrier around
  the call (B6, B7) — R19, R12c

#### Runtime
- `runtime/bayan-rt.c`, `runtime/bayan-rt.h` — the pool in `byn_worker_set`, its queue, lazy threads, the join in
  `byn_worker_stop`, the inline path (B3, B5); the per-worker callback request served by `byn_sched_run` (B6); the panic
  barrier helpers (B7); `BYN_RUNTIME_VERSION` bumped once; `src/driver/runtime.byn` regenerated

#### Driver and tooling
- `src/driver/audit.byn` (`t6Bypasses`, line 126) — B10 — R19
- `src/driver/bounds.byn`, `scripts/release/memory-gate.sh` — the bound blocks below — R14

#### Not touched
- `bootstrap/` beyond its regeneration through `scripts/selfhost/land.sh` (the compiler declares no `extern c`, so its
  C gains no pool call, R13); `src/sabk/`; `lib/std/`.

### Data / interfaces (phase 3)
```cs
extern c {
    @sendable because "libgit2 is built with threads; one repository is used by one call at a time"   // B8
    struct GitRepository
    @blocking c_int git_repository_index(out GitIndex* index, GitRepository* repo)   // runs on the pool; uses suspend
    readonly u8* git_repository_path(GitRepository* repo)                              // inline; listed by bayan audit
}
```

- Runtime ABI (new, names proposed here): `uint32_t byn_blocking_call(void (*thunk)(void*), void* frame, const char*
  name, const char* file, int line)` returns 0 once the call has returned, or the cancel status while the request was
  still queued; it runs `thunk(frame)` inline in the cases of B5. `byn_worker_set` gains the pool (threads, queue,
  lock). `byn_callback_call`, one entry point that runs the thunk's call on the thread stack inside the panic barrier
  (B6, B7; renamed from a `byn_callback_enter`/`byn_callback_leave` pair, *Phase 3 — Answers*).
- Contracts:
  - At most `blocking` pool threads of a set are in C at once; a further caller parks in FIFO order.
  - A fiber whose call is in C resumes only after the call returns, on its home worker (L065).
  - A cancel never unwinds a frame below a C frame: on a pool call it is acted on after return; in a callback it waits
    until the callback's extern returns to Bayān.
  - A panic whose chain reaches a callback's barrier aborts.
  - Every pool thread a set started is joined before its `provide io:` block (or `main`) returns.
- Diagnostics: no new code under the conservative options. Reused: BYN6017 (B8), BYN6002 and BYN6012 (B2), BYN6020
  (B2, R18), BYN1016 and BYN8001 (attribute placement and an empty `because`), BYN2888 and BYN6005 (callbacks, as
  built). Open question 3 (a) would add none either (BYN1016 for a note beside `@blocking`, BYN8001 for an empty one).

### Testing (phase 3)
Acceptance rows for R19 (the spec leaves them to this plan; timing bounds scale with `BAYAN_TEST_TIME_SCALE`):
- Given `blocking: 2` and four fibers each calling a `@blocking` extern that sleeps 200 ms, when a ping arrives, then
  its reply is written while they sleep, at most two calls are in C at once, and the four end no earlier than 400 ms.
- Given a fiber in a 300 ms `@blocking` call whose `CancelSource` is canceled at 50 ms, then the call returns, its
  `defer canceling` runs after that (no earlier than 300 ms), and no other fiber is affected.
- Given a fiber queued behind a full pool, when its scope is canceled, then it leaves the queue without calling C.
- Given a C function that calls back while a fiber is running it, then the callback runs on the thread stack and
  returns to the fiber's C frame.
- Given a callback that panics inside an extern called under the fiber's `defer panicking`, then that handler does not
  run, the panic text is printed and the process aborts, killing live children.
- Given an `extern c` block with one `@blocking` function and one unmarked, then `bayan audit` lists only the unmarked
  one.

Cases:
- `run/` (`// os: unix` where they use libc `usleep`, a Windows twin with kernel32 `Sleep`): `blocking-extern-pool-bound`,
  `blocking-extern-ping`, `blocking-extern-cancel-waits`, `blocking-extern-queued-cancel`,
  `blocking-extern-deadline-after-return` (`scope(timeout: 50ms)` around a 200 ms call fails with
  `DeadlineError.exceeded` after the call), `blocking-extern-under-blocking` (inline, `#:io blocking`),
  `blocking-extern-out-pointer` (an `out` slot and a NULL check after the wake), `callback-on-fiber` (`qsort` with a
  comparator, called from a spawned child), `callback-panic-aborts` (`.stderr`, `.exitcode`),
  `callback-on-pool-thread` (a `@blocking` extern that calls back; the callback prints).
- `run/*.test` under `Io.Simulated`: `run/simulated-blocking-extern-inline.test` (inline, virtual clock unchanged).
- `diag/`: `blocking-extern-undeclared-suspend` (BYN6002), `blocking-extern-on-wasm32` (BYN6012),
  `mutex-guard-across-blocking-extern` (BYN6020), `blocking-extern-argument-not-sendable` (BYN6017 on an unvouched
  opaque pointer), `sendable-because-on-extern-struct` (accepted, no diagnostic), `sendable-because-c-handle` (the
  pending case finished, B9).
- `cli/`: `tests/cases/cli/BlockingAuditTests/` (new, named here) for B10; `src/driver/audit-t29.test.byn` gains a block
  for the per-function rows.
- Compiler test blocks: `src/semantics/sendable.test.byn` (pointer rows, B8, B9).
- Runtime C tests: `runtime/tests/blocking-pool.c` (new: the bound, FIFO order, the queued cancel, the join at stop,
  the inline path), `runtime/tests/callback-stack.c` (new: the callback's stack address is outside the fiber's
  stack; the scheduler runs no other fiber during it), `runtime/tests/callback-panic-barrier.c` (new).
- Memory bounds: a `bound: ` block for 10,000 `@blocking` calls from 1,000 fibers under `blocking: 4`; the pool's
  thread count and RSS recorded in `docs/memory-leaks.md`.
- Stress: the `run/` cases above with four I/O workers, and the runtime C tests under ThreadSanitizer, on wp1 or wlt1.

### Risks & mitigations (phase 3)
- A thread-affine C library (GUI toolkits, OpenGL, a non-thread-safe SQLite build) breaks when its calls move to a pool
  thread. Mitigation: B8 makes the handle's author write `@sendable because`; the §13.11 text says not to mark such
  calls `@blocking`.
- C thread-local state (`errno`, `GetLastError`) lives on the pool thread. Bayān has no `errno` access today; a later
  one must read it in the pool thunk. Mitigation: a note in §13.11.
- A deadline cannot cut a C call short (B4). Mitigation: documented; the watchdog of P18 reports a long cancel.
- Every pool thread blocked in a call that waits for another pool call deadlocks the pool. Not detected, as R12 does
  not detect waits through the OS. Mitigation: the §13.11 text; `blocking` is sized per program.
- Two switches per callback (B6) slow callback-heavy C (`qsort` over a million items). Mitigation: measured in the
  bounds task; a direct call when the fiber's stack has room is a later option, not phase 3.
- `Io.Simulated` runs a `@blocking` call inline, so a test whose C call waits on another fiber hangs. Mitigation: the
  §20 text; Decision 7's refusal of real waits is the model.

### Phase 3 — Answers
Owner, 2026-12-11, after a Neon review (neon-think2) of the questions below.
- Q1 (a), Q2 (a), Q4 (a) as drafted. Risks Neon named, kept here: marking an existing extern `@blocking` later changes
  every public signature above it (authors may leave blocking C calls unmarked); a per-type `@sendable because` cannot
  express per-instance C thread safety (SQLite `FULLMUTEX` per connection), and primitive pointers pass unchecked; a
  burst of calls keeps its threads' touched stack pages and C allocator state (malloc arenas, TLS) until the set stops,
  so the release gate measures RSS after a burst.
- Q3: (b) in phase 3; (a) `@nonBlocking because` later, as its own change.
- Q5: (a) **in every build**, not debug only. The wrapper saves the worker's extern-name slot, stores its name before the
  C call and restores the saved value after, so a callback that calls another extern does not clobber it. Phase 3
  measures a tight extern loop with and without the store; a measurable regression is reported to the owner, with
  debug-only as the fallback.
- Names: `byn_blocking_call`, `bynh_blk_<fn>` and `BlockingAuditTests` stay. The callback entry is one function,
  `byn_callback_call`: an enter/leave pair fits the panic barrier, not the switch from fiber stack to thread stack.

### Phase 3 — Open questions
1. **Does a `@blocking` call have `suspend`?** R19 says callers park; R8b's list of `suspend` operations predates it.
   - (a) Yes (B2). Callers declare or infer `suspend`; BYN6012 on `wasm32` and BYN6020 for a guard follow. **Most
     conservative.**
   - (b) No effect: the parking is the runtime's business, like an inline extern call. No signature changes, but a
     `Mutex` guard held across the call is not reported and `wasm32` runs it inline.
   ```cs
   // (a): Aisha's public function declares suspend; under (b) its `uses` would stay empty
   public i64 nextChange(c_int watch, Span<u8> buffer) uses suspend {
       unsafe because "watch is the inotify descriptor this module opened" {
           let c_long n = read(watch, buffer.pointer, c_size(buffer.length))
           return i64(n)
       }
   }
   ```
   Recommended: (a).
2. **What may cross to the pool thread?** R16 asks for C handles admitted by `@sendable because`; design §8.6 asks for
   it on the SQLite connection.
   - (a) Each pointer argument's pointee must be sendable; an opaque extern struct is vouched with `@sendable because`
     on its declaration (B8). **Most conservative.**
   - (b) No check: the `unsafe because` around the call vouches for it.
   - (c) As (a) for opaque structs only; pointers to primitives and `@cLayout` structs (buffers) always pass.
   ```cs
   extern c {
       @sendable because "sqlite3 is opened with SQLITE_OPEN_FULLMUTEX"   // (a), (c): required; (b): not needed
       struct Sqlite3Stmt
       @blocking c_int sqlite3_step(Sqlite3Stmt* stmt)
   }
   ```
   Recommended: (a); under (a) and (c) primitive buffers pass anyway, so (c) differs only in `@cLayout` structs with
   pointer fields.
3. **The "non-blocking note" of R19's audit listing.**
   - (a) An attribute `@nonBlocking because "…"` on an extern function (name proposed here; listed by `bayan audit`
     with its reason, BYN8001 when empty, BYN1016 beside `@blocking`).
   - (b) No note: `bayan audit` lists every extern function without `@blocking`. **Most conservative** (adds no
     syntax; never hides an unmarked call).
   - (c) A doc-comment marker (`/// non-blocking: …`), read by the token-only audit.
   ```cs
   extern c {
       @blocking c_int git_fetch(GitRemote* remote)
       @nonBlocking because "reads a field; no I/O"           // (a)
       readonly u8* git_reference_name(GitReference* reference)
   }
   ```
   Recommended: (a), after (b) ships.
4. **Pool threads when idle.**
   - (a) Started lazily, kept until the set stops (B3). **Most conservative.**
   - (b) As (a), and a thread idle for 10 s exits.
   ```cs
   provide io: Io.Evented(workers: 1, blocking: 4) {
       scope {
           spawn reindex(bilalRepo)   // the first @blocking call starts one pool thread; under (a) it stays
       }
   }
   ```
   Recommended: (a); (b) can follow without breaking code.
5. **Should the watchdog name the extern a fiber is stalled in?** Design R6 lists "watchdog names the stalling
   extern"; R18c does not.
   - (a) In debug builds the extern wrapper records its name in the worker's counters before the C call, and P18's
     long-run line says ``in the extern `{name}` ``.
   - (b) Not in phase 3; P18 names the fiber and its spawn site. **Most conservative.**
   ```cs
   // (a): watchdog: fiber `serveAisha` (main.byn:12) has run 340 ms in the extern `sqlite3_exec` without a suspend point
   ```
   Recommended: (a), as a small debug-only addition.

### Coverage check (phase 3)
| R | Covered by |
|---|---|
| R19 pool, park when full | B3, B5; Runtime; Testing `blocking-extern-pool-bound`, `-ping`, `-queued-cancel`, `blocking-pool.c` |
| R19 no unwind across C frames | B4, B6; Testing `blocking-extern-cancel-waits`, `-deadline-after-return`; §18.1 rule 1 as built (`diag/ffi-callback-suspends`) |
| R19 callback switches to the thread stack | B6; Testing `callback-on-fiber`, `callback-on-pool-thread`, `callback-stack.c` |
| R19 panic in a callback aborts | B7; Testing `callback-panic-aborts`, `callback-panic-barrier.c` |
| R19 `bayan audit` listing | B10; Open question 3; Testing `BlockingAuditTests` |
| R16 (C-handle case, phase 2's partial row) | B8, B9; Testing `sendable-because-c-handle`, `sendable-because-on-extern-struct`, `blocking-extern-argument-not-sendable` |
| R17 (`blocking` size used) | B3; Testing `blocking-extern-pool-bound` |
| R8b, R20 (effect of a `@blocking` call) | B2; Open question 1; Testing `blocking-extern-undeclared-suspend`, `blocking-extern-on-wasm32` |
| R18 (guard across a `@blocking` call) | B2; Testing `mutex-guard-across-blocking-extern` |
| R12c (abort from a callback) | B7 |
| R13 | Not touched (no `extern c` in the compiler) |
| R14 | Data / interfaces (no new code); Spec and documents (pages, memory rows); Testing (bounds) |
| R18c (stalled extern named) | Open question 5; not in phase 3 under (b) |

Gaps: none under the conservative options. Left to other specs, as phases 1 and 2 left them: kqueue and epoll (the
sockets spec, Needs decision 7 (a) of phase 2), `Fiber.sleep(until:)` (R8, `std.time`), the §18.1 registry (spec 023).
