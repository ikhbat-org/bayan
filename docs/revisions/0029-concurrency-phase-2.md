# 0029 — Concurrency phase 2: workers, sending and sharing, locks and shared state

Status: draft (number 0029 was the next free number on `feat/027-effects` when written, 2026-12-09; `feat/030-generators` also holds a `0029-generators.md`, so whichever merges second renumbers, see the handoff's P2W3-1; owner approval of the phase 2 plan 2026-12-08 (T142) with Needs decisions 1–12 answered 1a–12a; text written 2026-12-09)
Release: unscheduled (phase 2 of spec 027, merges after 0.5.0 ships)
Sources: spec 027 (`docs/specs/027-concurrency/027-spec.md` R15–R18c, D8) and its plan's *Phase 2 — Approved* section (P1–P18, Data / interfaces, *Needs decision (phase 2)* 1–12 with the owner's answers); `docs/bayan-concurrency.md` (design R1, R4, R5, R6, §2, §5, §6, §11); SPEC §4.2, §5.2, §9.4, §13, §14, §15.1 and Appendix A as left by revisions 0027 and 0028; T201's reserved codes (`docs/diagnostics-allocated.txt`)

## Problem

1. §13 is phase 1 text: its opening paragraph lists several workers, sendable and shareable types, `scope(workers: .compute)`, `Mutex`, `AsyncMutex`, `Arc<T>` and `@threadLocal` as later phases with their own revisions. Spec 027 phase 2 builds them, so the spec needs their rules.
2. §4.2 says a mutable module-level `var` must be `Atomic<T>`, `Mutex<T>` or `@threadLocal`, but Bayān has no module-level storage: a top-level `var` outside the entry module is BYN2015 and in the entry module is a local of the synthesized `main` (T248's finding, plan P17). The rule has nothing to check.
3. §13.6, §9.4 rule 8 and §15.1 cite BYN3217 for a borrowed channel item, and §13.1 cites BYN6013 for `workers:` other than 1. R9 says phase 2's `ISendable` replaces BYN3217, and one rule gets one code (phase 1 Decision 10).
4. Design §6 writes `map[key]` and `map.size` on a guard, which needs member and index forwarding from a guard to its content, a rule nothing else in the language has (plan Needs decision 5).
5. Design §2 and phase 1 Decision 2 put kqueue and epoll in phase 2; without sockets a worker watches a handful of descriptors (plan P3, Needs decision 7).

## Decision

1. **Workers (R15, P1, P2, Needs decisions 1 (a), 7 (a)).** `Io.Evented(workers: n)` runs `n` worker threads, each with its own ready queue, timers and event loop (`poll(2)` on POSIX, an I/O completion port on Windows; kqueue and epoll come with the sockets spec). A fiber never moves: it runs only on the worker it was placed on, and a wake from another worker reaches it through that worker's inbox. A plain `spawn` child runs on its parent's worker, so children keep borrowing the parent's locals (§13.2). A `.compute` child goes to the least-loaded worker of a separate compute pool; least-loaded means the fewest resident fibers, ties to the lowest id. The least-loaded rule for I/O workers applies to work with no parent fiber (accepted connections, with the sockets spec), so until then I/O workers past the first stay idle. Workers start lazily, belong to the `Io.Evented` value that started them, and are joined when its `provide io:` block ends (for `main`'s `Io`, when `main` returns, before the final flush). A nested `provide io: Io.Evented(…)` runs its block on the current thread as worker 0 of its own set. The abort path does not join (§13.8).
2. **`Io.Evented(workers:, compute:, blocking:)` and the manifest (R17, P9, Needs decision 3 (a)).** Each argument is optional and is an `i64` or `.perCore` (`enum WorkerCount { perCore }`, a new built-in; `.perCore` is the machine's core count). A constant below 1 is BYN6011; a computed one below 1 traps with BYN6011's message. `package.byn` gains `workers: Workers { io, compute, blocking }`, each `.perCore` or an integer of at least 1 (defaults `.perCore`, `.perCore`, 64); `blocking` is read and checked now and used by phase 3. A library manifest with `workers:` is invalid (a library never chooses an `Io`). A built program's `main` runs on `Io.Evented(workers: <io>)` with the manifest's sizes; `bayan run` and scripts keep one I/O worker, and their compute pool has the manifest's or default size. `#:io evented` keeps meaning one I/O worker. BYN6013 retires.
3. **`ISendable` and `IShareable` (R16, P10).** Both are derived from a type's fields, never written. The derivation returns the field path and the offending type for the message.
   - Sendable: primitives, `string`, enums; a struct, tuple, union, `List<T>`, `Map<K, V>`, `T?` or `Untrusted<T>` whose parts are sendable and relocatable; `Sender<T>` when `T` is; `CancelSource`; `Arc<T>` when `T` is sendable and shareable; `Atomic<T>`; `Mutex<T>` and `AsyncMutex<T>` when `T` is sendable; a function value that captures nothing; a type marked `@sendable because "…"`. Not sendable: every borrow (`Span<T>`, `ReadOnlySpan<T>`, text views, `dyn ref`, `ref` captures, `Task<T>`, guards), `Receiver<T>`, `Child`, `ChildStdin`, `ChildReader` (bound to one worker's event loop), and borrows of `@threadLocal` data.
   - Shareable: every plain value whose parts are shareable; `Mutex<T>` and `AsyncMutex<T>` when `T` is sendable; `Atomic<T>`; `Arc<T>` when `T` is sendable and shareable; `Sender<T>` when `T` is sendable; `CancelSource`; a read-only borrow of a shareable value. Not shareable: `Span<T>` and every other mutable borrow, `Receiver<T>`, `Child` and its split handles, and anything not sendable for a reason other than holding a borrow.
   - A value crosses threads only through a channel, a `.compute` spawn's arguments and result, and `Arc<T>`'s content. A value that is not sendable reaching a channel item or a `.compute` argument, result or error is BYN6017 (`NotSendable`); a read-only borrow into `.compute` or an `Arc<T>` content that is not shareable is BYN6018 (`NotShareable`). Both name the field path: "`Session` can't move to another thread: `Session.cache` is `Rc<UserCache>`".
4. **`@sendable` (R16, P11, Needs decisions 4 (a), 10 (a)).** On a type declaration (struct, union, enum, distinct type), bare `@sendable` asserts that the derivation holds and is BYN6019 (`SendableContractBroken`) with the field path where it does not. `@sendable because "…"` makes the type sendable whatever thread-bound handles its fields hold (`Receiver<T>`, `Child`, `ChildStdin`, `ChildReader`, and C handles once spec 023 #17 lands); its fields must still hold no borrow and no `Owned<T>`, since the reason vouches for thread safety, not for relocation (BYN6017 at the attribute, naming the field). An empty reason is BYN8001. `@sendable` anywhere else is BYN1016. `bayan audit` lists every `@sendable because` with the other bypasses; `bayan audit --sendable` compiles the package and prints every public type's sendability, sorted, so a change shows in the diff of two runs.
5. **`scope(workers: .compute)` (R17, P6, Needs decision 2 (a)).** The children of such a scope run on the compute pool, each in its own child arena. Its spawn arguments are moved values that must be sendable, or read-only borrows that must be shareable; a `ref` argument is BYN6024 (`ComputeRefArgument`). The result and the error set must be sendable. The parent relocates the result at `join()` and frees the child's arena. `.compute` is the only value of `workers:`; another is a type mismatch. Under `Io.Blocking` and `Io.Simulated`, `.compute` children run inline, in order.
6. **Channels across workers (R9, R16, P5, Needs decision 8 (a)).** A channel's sender and receiver may be on different workers. `ISendable` replaces phase 1's item rule: `Channel<T>.open` with a `T` that is not sendable is BYN6017, which replaces BYN3217 and BYN3221; both retire.
7. **`CancelSource` (R16, P4).** `src.cancel()` works from any worker and reaches scopes on every worker; `CancelSource` is sendable and shareable.
8. **`Mutex<T>` (R18, P12, Needs decisions 5 (a), 9 (a)).** `Mutex(move value)` (`uses alloc`) moves `value` into a lock, a `unique` `Mutex<T>`. `m.lock()` takes the lock and returns a `unique` `MutexGuard<T>` that borrows `m` (§9.4 rule 8), so it cannot be stored or returned past `m` (BYN3002, BYN3003). `guard.value` is a `ref` to the content for the guard's life. The lock is released when the guard's block ends, or early by the consuming method `guard.unlock()` (declared `unlock(move this)`); a use after it is the use-after-move error, BYN2781. There is no `Mutex.with`. A `lock()` by the worker that already holds the mutex panics, naming the mutex and the first lock's line. `Mutex(move value)` with a `T` that is not sendable is BYN6017. Taking two mutexes in opposite orders on two workers is not detected; take locks in one order.
9. **`AsyncMutex<T>` (R18, P14).** `AsyncMutex(move value)` (`uses alloc`) makes a `unique` `AsyncMutex<T>`; `lock()` has `suspend`, parks the fiber in a FIFO queue while the mutex is held, and unwinds on cancel, leaving the queue. Its `AsyncMutexGuard<T>` reaches the content through `.value`, may be held across suspend points, and hands the mutex to the first waiter when dropped or unlocked. A second `lock()` by the holding fiber panics.
10. **The suspend rule (R18, R18b, P15).** A `Mutex` guard alive at a suspend point (§13.5), including a `defer` body that suspends while the guard is alive, is BYN6020 (`GuardAcrossSuspend`). A borrow of `@threadLocal` data alive at one is BYN6021 (`ThreadLocalBorrowAcrossSuspend`). An `AsyncMutex` guard is exempt.
11. **`Arc<T>` and `Atomic<T>` (R18b, P16, D8, Needs decision 11 (a)).** `Arc(move value)` (`uses alloc`) moves `value` into a counted block; `arc.share()` makes another handle (§5.2); `arc.value` is read-only; the last handle dropped, on any thread, drops `T`, so `T` must be sendable and shareable (BYN6018 otherwise). `Arc<T>` is `unique`. `Atomic(value)` holds a `bool` or an integer type inline (BYN6022, `AtomicTypeNotSupported`, otherwise) and is `unique`; its members are `load()`, `store(_)`, `add(_)` (returns the old value), `exchange(_)` and `compareExchange(expect:, to:)` (returns whether it stored), all sequentially consistent. There are no memory-order parameters.
12. **Shared places live in the general heap (P13).** The content of a `Mutex<T>`, `AsyncMutex<T>`, `Arc<T>` and a `@threadLocal` variable outlives every fiber that touches it, so it is in the general heap, never in a child or request arena; every value stored into it is relocated there first. Design §11's rule that `@threadLocal` data cannot hold references into the request arena holds by construction.
13. **Module-level storage and `@threadLocal` (R18b, P17, Needs decision 12 (a)).** A top-level `var` declared `@threadLocal`, or of type `Atomic<T>` or `Mutex<T>`, is module storage in any module: a module member, visible across modules by §4.1's rules, initialized from a constant initializer (no runtime static initializers). A module-level `Mutex<T>` is initialized as `Mutex(<constant>)`, in static storage; dropping it does nothing, and it lives until exit. `@threadLocal` gives each worker (I/O and compute) its own copy, initialized when the worker starts; a `.compute` child sees its compute worker's copy. Any other top-level `var` outside the entry module is BYN6023 (`ModuleVarNotSynchronized`), replacing BYN2015 there; in the entry module it stays a local of `main`. `@threadLocal` on a local, a field or a `let` is BYN1016.
14. **Process-wide behavior (R15, P7, P8).** `Symbol.intern` is safe from every worker, and equal texts get equal symbols. One `print` call's bytes are never split by another worker's. A panic on any worker aborts once (§13.8).
15. **The debug watchdog (R18c, P18, Needs decision 6 (a)).** In debug builds of a program with `suspend`, a watchdog thread reports on stderr, once per occurrence, a fiber that has run past 100 ms without a suspend point (naming it and its spawn site), a cancel not finished after 1 s (naming the `defer` that holds it), and a deadlock: a scope tree whose fibers are all parked on `join()`, scope exits or `AsyncMutex` locks held inside the tree, or the whole program when every fiber is parked on internal waits with no timer, descriptor or child pending. Partial deadlocks through channels are not reported. The thresholds are provisional. The watchdog never stops the program and is off under `Io.Simulated` and `Io.Blocking`. Safe and fast builds contain none of it.
16. **Phase 3 is not in this revision.** `@blocking` externs and the blocking pool (R19) get their own revision; `blocking:` is read and checked only.

### The owner's answers (2026-12-08), quoted from the plan

1. "**Decided 2026-12-08 (owner): (a).**" — a plain `spawn` child stays on its parent's worker; the least-loaded rule applies to work with no parent fiber (accepted connections, with the sockets spec) and to `.compute`.
2. "**Decided 2026-12-08 (owner): (a).**" — a `ref` argument into `.compute` is rejected (`ComputeRefArgument`).
3. "**Decided 2026-12-08 (owner): (a).**" — `Io.Evented(workers:, compute:, blocking:)` with the manifest's names.
4. "**Decided 2026-12-08 (owner): (a).**" — `bayan audit` prints every public type's sendability, sorted, and a change shows in the diff of two runs (no new file).
5. "**Decided 2026-12-08 (owner): (a).**" — a `value` member, a `ref` to `T` for the guard's life (`map.value[key]`); the same for `AsyncMutexGuard<T>` and `Arc<T>`'s read-only access.
6. "**Decided 2026-12-08 (owner): (a).**" — the detector reports scope trees parked on `join()`, scope exits or `AsyncMutex` locks held inside the tree, and the whole program when every fiber is parked on internal waits with nothing pending (no false reports).
7. "**Decided 2026-12-08 (owner): (a), agree with P3: one poll/IOCP loop per worker, kqueue and epoll deferred to the sockets spec.**"
8. "**Decided 2026-12-08 (owner): (a), agree: retire BYN6013, BYN3217 and BYN3221.**"
9. "**Decided 2026-12-08 (owner): (a), `Mutex(move value)` and `g.unlock()`.**"
10. "**Decided 2026-12-08 (owner): (a), `bayan audit --sendable` compiling behind a flag.**"
11. "**Decided 2026-12-08 (owner): (a), `unique` `Atomic<T>` with `compareExchange(expect:, to:)`.**"
12. "**Decided 2026-12-08 (owner): (a), module-level `var` storage as prerequisite tasks T263–T265.**"

## Sections

- SPEC Header: `Revisions applied: 0001–0029`.
- SPEC §1: the `Async` row names one worker in phase 1 and one per core in phase 2.
- SPEC §4.2: the module-level `var` rule (decision 13).
- SPEC §5.2: `share()` names `Arc<T>` beside `Sender<T>` and `CancelSource` (decision 11, D8).
- SPEC §9.4: rule 8's fiber bullet cites BYN6017 for channel items, and a guard borrows its mutex (decisions 6, 8).
- SPEC §13: the opening paragraph's phase note lists only phase 3 as later.
- SPEC §13.1: `Io.Evented(workers:, compute:, blocking:)`, `.perCore`, the manifest, workers and placement, the stop at the end of `provide io:` (decisions 1, 2); BYN6013 gone.
- SPEC §13.2: the `workers:` option row (decision 5).
- SPEC §13.5: the suspend points include `AsyncMutex.lock`.
- SPEC §13.6: the item rule is `ISendable` (BYN6017) (decision 6).
- SPEC §13.9 (new) *Sending and sharing*: decisions 3–7.
- SPEC §13.10 (new) *Locks and shared state*: decisions 8–15.
- SPEC §14: the `suspend` row names `AsyncMutex.lock`.
- SPEC §15.1: a channel of stdin chunks is BYN6017.
- SPEC §23: a script's default `Io` is one I/O worker, as for `bayan run` (no longer "as for every entry point").
- SPEC Appendix A: one row with three settlements (a fiber never moves; sendability is derived; no `Mutex.with`).
- `docs/bayan-concurrency.md` §2, §5, §6: point to §13; one `poll`/IOCP loop per worker; guard examples use `.value`.
- `docs/bayan-library-tiers.md`: the marker-interface row and the `std.fiber` row.
- `docs/memory-leaks.md`: rows for worker inboxes, per-worker stack caches, the compute pool, the child slot table, the kept symbol arrays and the watchdog thread.
- `docs/bayan-feature-history.md`: rows under §4 and §13 (the §13 row names the companion sections).

## Codes

All `// target: 6xxx concurrency`, reserved as `plan` rows by T201; the message text is a draft that the task landing each code fixes with its explain page.

- BYN6017 `NotSendable`: "`{0}` can't move to another thread: `{1}` is `{2}`" (R16; replaces BYN3217 and BYN3221).
- BYN6018 `NotShareable`: "`{0}` can't be read from another thread: `{1}` is `{2}`" (R16).
- BYN6019 `SendableContractBroken`: "`{0}` is marked `@sendable`, but `{1}` is `{2}`" (R16).
- BYN6020 `GuardAcrossSuspend`: "the `Mutex` guard `{0}` is held across `{1}`, which suspends" (R18).
- BYN6021 `ThreadLocalBorrowAcrossSuspend`: "the borrow of `@threadLocal` `{0}` is held across `{1}`, which suspends" (R18b).
- BYN6022 `AtomicTypeNotSupported`: "`Atomic<{0}>` holds `bool` or an integer type" (R18b).
- BYN6023 `ModuleVarNotSynchronized`: "module-level `var {0}` must be `Atomic<T>`, `Mutex<T>` or `@threadLocal`" (R18b; replaces BYN2015 for a top-level `var` outside the entry module).
- BYN6024 `ComputeRefArgument`: "a `.compute` child cannot take `ref {0}`" (R16, R17).
- Retired: BYN6013 `WorkersNotOne`, BYN3217 and BYN3221. Their descriptors and explain pages stay, marked retired in phase 2; their `diag/` cases are re-recorded with the new codes.
- Reused: BYN6011 (`workers:`, `compute:`, `blocking:` below 1), BYN8001 (empty `because`), BYN1016 (`@sendable` and `@threadLocal` misplaced), BYN3002 and BYN3003 (a guard escaping its mutex), BYN2781 (a guard used after `unlock()`, the use-after-move error; the plan's Data / interfaces and T285's `mutex-guard-used-after-unlock` name BYN3006, `MovedWhileBorrowed`, which is not what a use after a consuming call reports), the type mismatch for `workers:` other than `.compute`, the manifest's invalid-field report.

## Sūq files

None affected now. Sūq has no module-level `var` and no `.compute` work; a server example using `@threadLocal` and `scope(workers: .compute)` can follow with the sockets spec.

## Effect on work already done

- Nothing built changes with this revision; the new text is tagged `(not in 0.4)` and is provisional under the rev 0023 rule. Phase 2 merges after 0.5.0 ships.
- Phase 1's `diag/` cases that expect BYN3217, BYN3221 or BYN6013 (`channel-borrowed-item`, T164's `chunk-crosses-channel` among them) are re-recorded with BYN6017 or removed with BYN6013's check, when the tasks retiring them land.
- A top-level `var` outside the entry module changes code from BYN2015 to BYN6023 when T263–T265 land.
- Design §2, §5 and §6 are edited in place: §2's kqueue and epoll move to the sockets spec (decision 1), §6's guard examples gain `.value` (decision 8).

## Diff

The text is applied to `docs/bayan-spec.md`, `docs/bayan-concurrency.md` §2, §5, §6, `docs/bayan-library-tiers.md` and `docs/memory-leaks.md` in the changes that follow this file (spec 027 T203–T205).
