# 027 — Parity matrix

Status: draft
Release: unscheduled (phase 1 ships in 0.5.0, phase 2 after it)
Sources: `./027-spec.md` (R, D, P ids), `./027-plan.md` (phase 1 and the Phase 2 section), `./027-tasks.md`,
`docs/bayan-spec.md` §13

Compares Bayān's concurrency with Go, Rust with tokio, Kotlin coroutines, Swift structured concurrency, Zig and Java
virtual threads.

## How to read it
- **Bayān today** is phase 1 as built: tasks T1–T141 and T144–T169 are ticked, one worker thread. **Bayān with phase 2**
  is planned only: every phase 2 task (T200–T296) is unticked, so each cell in that column is a plan, not shipped code.
  Phase 3 (`@blocking` externs, R19) has no plan yet (T143 is unticked) and counts as missing in both columns.
- Bayān cells cite a spec requirement (R, D, P), a spec section (§), a plan decision or a task id. "Not specified"
  means no source covers it.
- The marker in an ecosystem cell compares Bayān with phase 2 against that ecosystem: `=` on par, `+` Bayān ahead,
  `-` Bayān behind or missing. Phase 1 gaps are visible in the two Bayān columns.
- Ecosystem facts were checked 2026-12-08 against Zig 0.16, Swift 6.4, JDK 25, Go 1.25, tokio 1.x and
  kotlinx.coroutines 1.9 (official docs and release notes; Zig cells from its 0.16 release notes and secondary
  sources). `verify` marks a cell no source settled; unmarked Go, tokio and Kotlin cells were not all checked.

## Matrix

| Capability | Bayān today (phase 1) | Bayān with phase 2 | Go | Rust + tokio | Kotlin coroutines | Swift | Zig | Java virtual threads |
|---|---|---|---|---|---|---|---|---|
| Structured scopes (no orphan task) | `scope` waits for all children; `spawn` only inside (R1, R2, L059, T56) | Same; `.compute` children also scoped (R17) | errgroup by convention, not enforced. + | JoinSet; `spawn` can detach tasks. + | `coroutineScope`; `GlobalScope` escapes. + | TaskGroup, `async let`; `Task.detached` exists. + | `Io.Group` (0.16). = | StructuredTaskScope, fifth preview (JEP 505). = |
| Cancellation model | Cooperative, at suspend points; no `catch` stops it (R6, L060, T65, T66) | Same; cancel cells work across workers (T211) | `context`, checked by hand. + | Drop future at next `.await`; tokens optional. = | Cooperative; exception can be swallowed. + | Cooperative; `CancellationError` is catchable. + | `error.Canceled` at cancel points (0.16). = | Interrupt flag at blocking calls; catchable. + |
| Timeouts, deadlines | `scope(timeout:/until:)` fails `DeadlineError` (R5, T71) | Same (R5) | `context.WithTimeout`. = | `tokio::time::timeout`. = | `withTimeout`. = | No stdlib timeout (verify). + | Timeout option on `Io` (verify). = | Timeout in scope config (verify). = |
| Shielding cleanup from cancel | `shield(timeout:)`; `defer` bodies shielded, 5 s cap (R7, T76) | Same (R7) | `WithoutCancel`, no grace timer. + | None built in; spawn a cleanup task. + | `NonCancellable`, no default cap. + | `withTaskCancellationShield` (SE-0504, 6.4). = | Cancel protection (verify). = | None; mask interrupts by hand. + |
| Channels and select | Bounded, many senders, one receiver; no select (R9, D5, Non-goals) | Channels cross workers (T212); select still a non-goal | `chan` and `select`. - | `mpsc`, `select!`. - | `Channel`, `select`. - | `AsyncStream`; no select. = | `Io.Queue`, `Io.Select` (0.16). - | `BlockingQueue`; no select. = |
| Bounded concurrency (scope limit) | `limit: n` parks `spawn` at the cap (R4, L062, T63) | Same (R4) | `errgroup.SetLimit`. = | `Semaphore` by hand. + | `Semaphore`, `limitedParallelism`. = | Manual TaskGroup pattern. + | Not built in (verify). + | `Semaphore` by hand. + |
| Multi-core parallelism | One worker thread (R12, §13.1) | `workers: .perCore`; fibers pinned, no stealing; plain `spawn` stays on parent's worker (R15, plan Approach) | Work-stealing over all cores. - | Work-stealing multi-thread runtime. - | `Dispatchers.Default` pool. - | Cooperative thread pool. - | `Io.Threaded` (verify). = | Carrier pool, work-stealing. - |
| CPU-bound offload | None (R17 is phase 2) | `scope(workers: .compute)`, separate pool (R17, T236) | Not needed; all goroutines run parallel. - | `spawn_blocking`, rayon. = | `Dispatchers.Default`. = | `@concurrent` leaves the caller's actor (SE-0461). = | Threaded `Io` (verify). = | Platform or ForkJoin pool. = |
| Blocking-call handling | Stdin and child waits park the fiber; other blocking calls stall the worker (R11, R12) | Same; `@blocking` pool is phase 3 (R19, R17 `blocking: 64`) | Runtime hands off the thread on syscalls. - | `spawn_blocking` pool. - | `Dispatchers.IO`. - | No pool; blocking starves threads (verify). = | Blocks the thread (verify). = | Unmounts on most I/O; native calls pin. - |
| Child processes tied to scope | Dropping a `Child` on any owner exit kills it (R10, L061, T116, T117) | Live-child list shared across workers (T213) | `CommandContext` kills on cancel only. = | `kill_on_drop`, default off. + | `ProcessBuilder`, manual. + | Subprocess tears down on cancel, configurable. = | `std.process.Child`, manual. + | `ProcessBuilder`, manual. + |
| Stdin and stream reads | `readLine(max:)`, `read(to:)` park one fiber; child pipes split per fiber (R10, R11, T104) | Same | Blocks one goroutine. = | `tokio::io::stdin`, helper thread (verify). = | Blocking read on `Dispatchers.IO`. = | Blocking or `FileHandle` (verify). = | Via `Io` reads (verify). = | Blocking read on a virtual thread. = |
| Data-race prevention | Single thread; `ref` borrows exclusive across siblings (R2, L063, T48) | `ISendable`/`IShareable` derived, field path in error (R16, T224) | Race detector at test time only. + | `Send`/`Sync`, derived. = | None. + | `Sendable` checking, Swift 6 mode. = | None. + | None. + |
| Locks across suspension (L064) | No `Mutex` yet (Goals, phase 2) | `Mutex` guard across suspend is an error; `AsyncMutex` allowed (R18, T243, T154 unticked) | Not checked. + | Std guard is `!Send`; clippy lint. = | `Mutex` suspends; held-lock not checked. + | `Mutex.withLock` closure is synchronous (SE-0433). = | Not checked. + | Not checked; `synchronized` no longer pins (JEP 491). + |
| Thread-local state | Not specified | `@threadLocal`; borrow across suspend is an error (R18b, T251, T252) | None; `context` values. = | `thread_local!`, `task_local!`. = | `ThreadLocal.asContextElement`. = | `@TaskLocal`. = | `threadlocal var`. = | `ThreadLocal`, `ScopedValue`. = |
| Deadlock and hang detection | Panic naming parked fibers when none can run; OS waits not detected (R12, T94, T168) | Debug watchdog: long runs, slow cancel, mutually parked scopes (R18c, T255–T257) | Fatal only when every goroutine sleeps. + | None built in; tokio-console (verify). + | `DebugProbes` dump only. + | None (verify). + | None. + | MXBean misses virtual-thread cycles. + |
| Function colouring | No keyword; `suspend` effect declared on public functions (§13, R8b, D6) | Same | No marker. - | `async`/`await`. + | `suspend` keyword. = | `async`/`await`. + | No marker. - | No marker. - |
| Generators | `Seq<T>` sync generators, state machine, no allocation (spec 030, on its branch) | Same; body may suspend once fibers are on `dev` (030 R9); cannot fail in v1 (030 D3) | `iter.Pull`, range-over-func. = | `gen` blocks unstable; crates (verify). + | `sequence {}`, `flow {}`. = | `AsyncSequence`, `AsyncThrowingStream`. - | None. + | None. + |
| Deterministic test scheduler | `Io.Simulated`, virtual clock (R12b, T95, T99) | Same; `.compute` runs inline (R17) | `testing/synctest`, stable since 1.25. = | `tokio::time::pause`. = | `runTest` virtual time. = | None standard (verify). + | None (verify). + | None standard. + |
| wasm32 support | Any `suspend` function is a compile error (R20, T128) | Same (R20) | `wasip1`, `js/wasm` run goroutines. - | tokio limited on wasm32 (verify). - | Coroutines on Wasm and WASI (1.9.0). - | wasip1, cooperative executor; threads experimental. - | wasm32 target; `Io` backend (verify). - | No standard target. = |
| Runtime size, dependencies | One C11 file, no new library; 1 MiB stack reserved per fiber, provisional (plan Tech, Decision 1, T138) | Adds worker threads; debug-only watchdog thread (plan P1, R18c) | Runtime in every binary, no deps. = | `tokio` crate and features. + | `kotlinx.coroutines` plus JVM. + | Runtime ships with toolchain. = | Standard library only. = | Needs a JVM. + |
| Debugging, IDE support | Not specified | Not specified | Delve goroutine view, pprof. - | tokio-console, tracing. - | IntelliJ coroutine debugger. - | Xcode, Instruments task view. - | Plain debugger, no fiber view (verify). = | Thread dumps, JFR, IDE. - |

## Gaps after phase 2
- **Select over channels:** a non-goal in the spec. Closest: Go `select`, Kotlin `select`, tokio `select!`.
- **Multi-consumer channels and unbuffered channels:** one receiver (D5) and capacity at least 1 (R9). Closest: Go
  channels, Kotlin rendezvous `Channel`.
- **Spreading plain `spawn` over workers:** plain children stay on the parent's worker and no work stealing exists
  (plan Approach, Needs decision 1); only `.compute` uses another pool. Closest: Go and tokio.
- **Blocking-call pool:** `@blocking` externs are phase 3 (R19) and unplanned (T143 unticked). Closest: tokio
  `spawn_blocking`, Kotlin `Dispatchers.IO`.
- **Suspension on `wasm32`:** refused outright (R20). Closest: Go `wasip1`, Kotlin/Wasm.
- **Fallible generators:** spec 030 v1 generators cannot fail (D3). Closest: Swift `AsyncThrowingStream`, Kotlin
  `flow {}`.
- **Debugger and IDE support for fibers:** not specified. Closest: Delve for Go, IntelliJ for Kotlin coroutines.
- **Thread-local state in phase 1:** not specified until `@threadLocal` (R18b). Closest: any of the six.
- **Select-free fan-in of timers and channels:** no way to wait on a channel and a deadline together except a scope
  `timeout:`. Closest: Go `select` with `time.After`.

## Where Bayān is ahead
- **No detached tasks:** `spawn` is an error outside a `scope`, and no API detaches (R1, R2, Non-goals). Go, tokio,
  Kotlin and Swift all have an escape hatch.
- **Cancel cannot be swallowed:** it is not an error value and passes every `catch`; only the canceled scope's
  boundary ends it (R6, L060). Kotlin, Swift and Java use catchable exceptions.
- **Cancel and failure cleanup are separate forms:** `defer canceling` runs on cancel only, `defer failing (e)` on
  failure only (R6, D3).
- **Cleanup is shielded by default:** every `defer` body is an implicit shield with a 5 s grace, and explicit
  `shield(timeout:)` is capped by the enclosing shield (R7). Go, tokio, Kotlin and Java leave it to the author.
- **Children borrow parent locals under the borrow checker:** a `ref` held by a child blocks the parent and siblings
  until join (R2, L063, T48). tokio's `spawn` needs `'static`.
- **Child processes never outlive their owner:** dropped on return, failure, cancel or abort (R10, L061, T124).
  Go, Kotlin, Swift, Zig and Java need manual cleanup.
- **Per-child arenas:** temporaries of a repeated request fiber are freed when the fiber ends (R2).
- **Scope options in the language:** `limit:`, `timeout:`, `until:`, `cancel:` and `policy:` on one block (§13.2).
- **Hangs become panics in phase 1:** every scheduler panics naming the parked fiber and its operation when no fiber
  can run (R12, D7, T168). Go reports only when all goroutines sleep.
- **Lock misuse is a compile error in phase 2:** a `Mutex` guard or `@threadLocal` borrow across a suspend point
  (R18, R18b, L064).
- **Effect-checked suspension without a keyword:** call sites look the same as plain calls, and BYN6002 makes public
  functions declare `suspend` (R8b, D6).

## Source conflict
`docs/bayan-spec.md` §13.7 says dropping a running `Child` kills its process tree. Spec R10 and task T166 (owner,
2026-12-06) say the child alone on POSIX, with the Job object ending the tree on Windows. The matrix follows R10 and T166.

## Performance
No cross-ecosystem numbers exist. The only measurements are Bayān's own: the P1 ping benchmark (median reply 29 µs
Linux, 8 µs macOS, 27 µs Windows, T138) and memory bounds in `docs/memory-leaks.md` (T133). Nothing here compares
speed or memory with another ecosystem, and phase 2 has no measurements at all. Run these with phase 2, each with the
equivalent program in the other ecosystems, not yet written:

| Benchmark | Measures | Go | Rust + tokio | Kotlin | Swift | Zig | Java |
|---|---|---|---|---|---|---|---|
| Spawn cost | Time to spawn and join an empty child, 1 million times | goroutine and `WaitGroup` | `tokio::spawn` and `JoinHandle` | `launch` in `coroutineScope` | `TaskGroup.addTask` | `Io.Group` async | `Thread.ofVirtual().start` and `join` |
| Channel ping-pong | Round trips between two fibers over capacity-1 channels | two `chan` | two `mpsc` | two `Channel` | two `AsyncStream` | `Io.Queue` | two `BlockingQueue` |
| 100k-fiber fan-out | 100,000 children, each sleeping then sending one item | goroutines | tasks in `JoinSet` | `launch` | `TaskGroup` | `Io.Group` | virtual threads |
| Memory per fiber | Peak RSS divided by parked fibers at 100k | parked goroutines | parked tasks | parked coroutines | parked tasks | verify | parked virtual threads |
| Cancel latency | Time from cancel to the last child's `defer` finishing, 10,000 children | `context` cancel | `CancellationToken` or abort | `Job.cancel` | `Task.cancel` | cancel on `Io.Group` | `StructuredTaskScope` cancel |

Bayān runs each under `Io.Evented(workers: 1)` and under `workers: .perCore`. Fiber stacks are 1 MiB reserved, so
memory per fiber is committed pages, not reserved size; measure RSS, not virtual size.
