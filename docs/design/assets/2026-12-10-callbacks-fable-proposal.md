**Premise corrections first**
- The typed index removes the dangling pointer but not the leak. An unreleased slot holding an `Owned<dyn I>` is the swift-cross-ui bug with an index instead of a pointer, and a reused index calls the wrong handler. Only the token rules below close the class.
- The cited sections do not match `HEAD`: function values are §3.16 and §9.4 rule 7, and §16.1 rule 9 exists only on `dev`. I read `dev:docs/bayan-spec.md`.
- 023 Phase 4 (T4.1 to T4.7) has no callback task, and the FFI handoff Q4 rejects function types in `extern`. The text in (b) is a new task set.
- Every name below (`Callbacks`, `*Key<I>`, `CallbackNotify`, `Reserved`, `Registration<U>`, `Io.Hosted`, `IHostLoop`, `Io.turn`) is proposed; none exists.
- Not verified: whether `Owned<T>` records its allocator today (no `Owned` in `dev:runtime/bayan-rt.h`), whether an `Owned` made from an `Arena` carries the arena's region, and whether `build.addCSource` is built.

## (a) Decisions

| # | Pick | Reason | Rejected |
|---|---|---|---|
| 1 | One runtime-owned registry per program; each slot is tagged with its owning worker thread. Registration is two-step: `reserve(move handler)` returns a `unique` `Reserved`, and arming it returns a `unique` `Registration<U>` holding the unregister function and its plain argument `U`. Drop order: mark closing, call the C unregister, then release the slot. | A static trampoline has only the key, so the table must be reachable from a static. C may call back during unregister (GLib runs destroy-notify inside `g_source_remove`), so the handler must still be alive then. Two steps because the C id exists only after the C call returns, and a failed C call just drops the `Reserved`. | Per allocator: the key cannot locate the table, and an arena reset would free slots C still names. Per thread: a foreign thread cannot resolve it. Free-then-unregister: a callback during unregister finds a dead slot. |
| 2 | Generation-checked keys (§9.6 shape), checked in every build mode. An unexpected mismatch panics, which aborts per §18. Expected late calls (a canceled one-shot, queued posts) hit a tombstone and return the trampoline's `else:` value silently. | Matches §9.7 (checks in all modes) and §9.6 (stale handles detected). A silent ignore would hide a binding declared with the wrong shape. | Plain typed index (T3.10): reuse calls the wrong handler. Ignore-and-count in fast mode: behaviour differs by mode. |
| 3 | The shape is the type of the user-data parameter (`ScopedKey`, `UnregisterKey`, `NotifyKey`, `OnceKey`, `PermanentKey`, `PostKey`), with no attribute. A mismatch is an ordinary type error. The destroy-notify parameter has type `CallbackNotify`, whose only value is `Callbacks.notify`. One runtime `release(key)` is the sole place a handler is dropped and is idempotent per generation. | The compiler cannot infer shape from a C signature; a type costs no flow analysis. A one-inhabitant notify type makes the empty destroy-notify unwritable. A single release point makes double free impossible on every path. | `@callback(.notify)` attribute plus a typestate check on the call site: more compiler work for the same guarantee. A token for no-unregister APIs whose drop does nothing: it lies about ownership. |
| 4 | Each slot has a depth counter. Release while depth > 0 calls the C unregister at once and defers the handler drop to the outermost return. A nested invocation of a `ref this` method panics; a read-only `this` method may re-enter. | The deferred drop keeps `this` valid for the rest of the running call. Two live `ref this` on one handler breaks §9.4 rule 5. | Forbid unregister inside a callback: GTK code does it routinely. Allow all re-entry: aliasing. |
| 5 | Default is owner-thread only, checked on every call (one compare, all modes); a foreign thread panics. Opt-in marshal with `PostKey<P>`: the C-side trampoline copies a pointer-free `@cLayout` payload into the owner's bounded inbox and calls `byn_sched_wake`; the handler runs later on the owning worker. Running a handler on the foreign thread is rejected now. `Reserved` and `Registration` are not `ISendable`. | `ISendable`/`IShareable` are 027 phases 2 and 3 and not built. A foreign thread has no `context`, fiber or allocator. `byn_sched_wake` already works from any thread (`runtime/bayan-rt.h:803`). No Bayān memory is touched off-thread, so unregister cannot race. | `Send`-safe handlers now: needs unbuilt traits and a foreign-thread context. Reject all foreign callbacks: loses `CVDisplayLink`, FSEvents and audio notifications. |
| 6 | At exit the runtime marks the registry closed; any later callback returns `else:` in every mode. It calls no C unregister and runs no handler `dispose`. Debug and test builds report each live non-permanent registration as one leak line with its registration site (a test fails, §9.2). The abort path closes the registry first. | C libraries may already be torn down by `atexit` order; calling into them is the crash-on-exit class. | Unregister everything at exit. Run permanent handlers' `dispose` at exit: side effects would differ by mode. |
| 7 | `Owned<dyn I>` records its allocator; the slot keeps it and release frees with it, whatever `context.allocator` is at drop. `Reserved` and `Registration` also borrow that allocator's region (§9.4 rule 8), so they cannot outlive an arena, and `arena.reset()` (rule 6) is blocked while one is live. `permanent()` requires the program-lifetime region. | Same rule as `Subscription` (§16.1 rules 5 and 9 on `dev`). Without the region half, a request arena ends while C still holds a live key and the generation check cannot see it. | Free with `context.allocator` at drop. A runtime-only check that the allocator is `General`. |
| 8 | Two functions. The host adapter gives the runtime a thread-safe `wake()`; the runtime gives the host a non-blocking `Io.turn()`. Under `Io.Hosted` the runtime's OS wait (descriptors and timers) runs on a runtime helper thread that calls `wake()` when something is ready or due. | It fits every host loop (`g_main_context_invoke`, `CFRunLoopSourceSignal` plus `CFRunLoopWakeUp`, `PostMessage`) with no fd proxying. The POSIX scheduler is `poll(2)` over many descriptors plus a wake pipe, so there is no single fd to hand over. Nobody polls. | Bayān loop primary with the host as a source: impossible on AppKit. Per-fd `watch`/`unwatch` in the host: the Win32 64-handle limit and a larger adapter. A timer tick: the 50 ms bug. |

How each C shape maps onto the token (decision 3):

| Shape (key type) | Token | Token drop | Who releases |
|---|---|---|---|
| Scoped (`ScopedKey`): C calls only during the extern call | `Reserved` | release | drop |
| Unregister (`UnregisterKey`) | `Registration<U>` | C unregister, then release | drop |
| Notify (`NotifyKey` + `CallbackNotify`) | `Registration<U>` | C remove only if the key is still live | the notify, exactly once |
| Once (`OnceKey`) | `Registration<U>` | with cancel: cancel, release. Without: drop the handler, leave a tombstone | the fire, or drop |
| Permanent (`PermanentKey`): no unregister | none; `permanent()` consumes the `Reserved` | n/a | never; counted separately |
| Post (`PostKey<P>`) | as Unregister or Notify | same; queued posts are discarded | drop or notify |

What would change my mind:
- **2:** a real same-thread C library that fires after unregister. Then add a per-binding tombstone period.
- **5:** 027 phase 3 landing. Then allow on-thread handlers bounded by `IShareable`, with a read-only `this`.
- **8:** measured hop latency hurting Midad's LSP pipes. Then add an optional single-fd fast path (kqueue or epoll).
- **1:** fibers migrating across workers in phase 2. Then the owner is the worker, and the token pins like a worker-bound I/O handle.

## (b) Draft spec text: §18.1 Callbacks from C

1. A function type may be a parameter of an `extern c` function. Its parameters and return are C types or key types; it has no `fails`, and `suspend` is not in its `uses`. The argument is a named function or a lambda that captures nothing (§9.4 rule 7).
2. A key type (`ScopedKey<I>`, `UnregisterKey<I>`, `NotifyKey<I>`, `OnceKey<I>`, `PermanentKey<I>`, `PostKey<P>`) is pointer-sized, is C `void*`, and is never null. Only the registry makes one. It has no operators and no conversion outside `bitcast` in `unsafe`.
3. An extern function with a function-typed parameter that mentions a key type has exactly one parameter of that same key type, the user data. It has exactly one `CallbackNotify` parameter if the key is a `NotifyKey`, and none otherwise.
4. A function-typed parameter that mentions no key type is stateless: nothing is registered and nothing is owned.
5. `CallbackNotify` is C `void (*)(void*)`. Its only value is `Callbacks.notify`. It is not optional.
6. The program has one registry, owned by the runtime. Slots never move and are not allocated from `context.allocator`. A slot holds a generation, a state, the registering worker thread, a call depth, the handler and the handler's allocator.
7. `Callbacks.reserve(move handler)` moves an `Owned<dyn I>` into a slot and returns a `unique` `Reserved` carrying the key. Dropping a `Reserved` releases its slot.
8. Arming consumes a `Reserved`.
   - For `UnregisterKey` and `NotifyKey` it takes a plain value `U` and a stored function `U -> void` (the C unregister) and returns a `unique` `Registration<U>`.
   - For `OnceKey` the function is optional.
   - `permanent()` consumes a `Reserved` of `PermanentKey` and returns nothing.
   - A `ScopedKey` is never armed.
9. Dropping a `Registration` whose key is stale does nothing. Otherwise, in this order: the slot becomes closing; the unregister function is called with `U`; then by shape:
   - `UnregisterKey`: the slot is released.
   - `NotifyKey`: nothing more.
   - `OnceKey` with a cancel function: the slot is released.
   - `OnceKey` without one: the handler is dropped and the slot becomes a tombstone until C fires once.
10. Release is the only operation that drops a handler. It takes the slot from live or closing to free once per generation, drops the handler through its vtable `drop`, and frees it with the recorded allocator. Releasing a stale key does nothing, in every build mode.
11. `Callbacks.notify` releases its key. A `OnceKey` slot is released when its call returns.
12. Release adds one to the generation. A slot whose generation reaches the maximum is retired and never reused. On a 64-bit target a key is a 32-bit index and a 32-bit generation starting at 1.
13. A trampoline reaches its handler only through `Callbacks.call(key, else: v, h => …)`. In every build mode it checks, in order:
    - Registry closed: returns `v`.
    - Tombstone: returns `v`, and frees the slot for a `OnceKey`.
    - Generation mismatch: panics `callback on a released registration`.
    - Calling thread is not the slot's thread: panics `callback on a foreign thread`.
    - Depth above 0 and the method takes `ref this`: panics `callback re-entered`.
14. A release while the slot's depth is above 0 defers the handler drop until the depth returns to 0. The unregister call of rule 9 is not deferred.
15. `Reserved` and `Registration<U>` are not `ISendable` and are dropped on the registering worker.
16. A `PostKey<P>` trampoline is supplied by the runtime. `P` is a `@cLayout` struct with no pointer field. On any thread it copies `P` into the owning worker's inbox, wakes the scheduler, and returns to C the constant given at `reserve`.
    - The inbox capacity is given at `reserve`. A post to a full inbox is dropped and counted in `registration.dropped`.
    - The handler runs on the owning worker in arrival order.
    - A queued post whose key is stale is discarded.
17. A handler never runs on a thread other than its slot's thread.
18. An extern call that passes a function has the `uses` of that parameter's function type, and the passed function's effects must be within it (BYN6005). A panic in a callback aborts (§18).
19. `Reserved` and `Registration<U>` borrow the region of the handler's allocator (§9.4 rules 3, 6 and 8). `permanent()` requires a handler whose allocator lives as long as the program.
20. At exit and on abort the registry closes before anything else is torn down. No unregister function and no handler `dispose` runs at exit. In debug builds and tests each live slot that is not permanent is reported as a leak with its `reserve` location, and tombstones are reported separately.
21. `provide io: Io.Hosted(by: host) { … }` runs fibers only inside `Io.turn()`.
    - `host.wake()` is callable from any thread and makes the host loop call `Io.turn()` on the owning thread.
    - `Io.turn()` never blocks: it runs runnable fibers up to a budget, and calls `host.wake()` if any remain.
    - The runtime calls `host.wake()` when a descriptor is ready, a timer is due, or `byn_sched_wake` is posted.
22. Under `Io.Hosted`, and whenever a registration is live, the all-fibers-parked panic of §13.1 does not fire.

## (c) New diagnostics

| Code | Meaning |
|---|---|
| BYN???? | A function type in an `extern` signature uses a non-C type, `fails` or `suspend` (rule 1). |
| BYN???? | A capturing lambda is passed to an `extern` function; help: move the state into a handler object and `reserve` it. |
| BYN???? | An `extern` function's callback mentions a key type but the function has no, or more than one, user-data parameter of that type (rule 3). |
| BYN???? | `NotifyKey` without exactly one `CallbackNotify` parameter, or `CallbackNotify` with another key type (rule 3). |
| BYN???? | `Reserved` armed with the wrong form for its key type (unregister function missing, or `permanent()` on a non-permanent key). |
| BYN???? | `PostKey<P>` payload is not `@cLayout` or holds a pointer (rule 16). |
| BYN???? | `permanent()` on a handler whose allocator has a region shorter than the program (rule 19). |
| BYN???? | A key type used outside an `extern` signature, a trampoline parameter or `std.ffi`. |

Reused codes:
- BYN2780: copying a token.
- BYN3002 / BYN3003: a token outliving its arena.
- BYN3217 or its 6xxx successor: a token crossing workers.
- BYN6005: callback effects over the bound.
- Ordinary type mismatch: wrong key shape, or a null or empty notify.

Runtime panics from rule 13: released registration, foreign thread, re-entered.

## (d) Tests

All `run/` cases need a small C fixture exposing one function per shape, plus `fire`, `fire_late`, `fire_nested` and `fire_on_thread`. libc has no portable user-data callback (`qsort_r` differs between macOS and glibc), so this depends on `build.addCSource`.

**`diag/`**

| Case | Proves |
|---|---|
| `ffi-callback-non-c-type`, `ffi-callback-suspends`, `ffi-callback-fails` | rule 1 |
| `ffi-callback-captures` | rule 1 |
| `ffi-callback-no-user-data`, `ffi-callback-two-keys` | rule 3 |
| `ffi-notify-missing`, `ffi-notify-wrong-shape` | rule 3 |
| `ffi-notify-null` (passing `null` or another function as `CallbackNotify`) | rule 5 |
| `ffi-key-shape-mismatch` (`UnregisterKey` passed where `NotifyKey` is declared) | decision 3 |
| `ffi-key-forged` (integer to key outside `unsafe`) | rule 2 |
| `ffi-registration-copied` | BYN2780 |
| `ffi-registration-outlives-arena`, `ffi-arena-reset-while-registered` | rule 19 |
| `ffi-permanent-from-arena` | rule 19 |
| `ffi-arm-wrong-form` | rule 8 |
| `ffi-callback-effect-over-bound` | rule 18 |
| `ffi-post-payload-pointer` | rule 16 |

**`run/`**

| Case | Proves |
|---|---|
| `ffi-callback-scoped` | rules 7 and 13: fires during the call, handler dropped after |
| `ffi-callback-unregister-order` (fixture fires once inside its unregister; handler `dispose` prints after it) | rule 9 order |
| `ffi-callback-notify-once` (notify arrives before the token drop, then the token drops; `dispose` prints once and the fixture's remove is not called) | rules 9, 10, 11 |
| `ffi-callback-notify-after-drop` | rule 9, notify path |
| `ffi-callback-once-fired`, `ffi-callback-once-dropped-first` (late fire returns `else:`) | rules 9, 13 tombstone |
| `ffi-callback-stale-panics` (`fire_late` after unregister; expected panic text and exit code) | rules 12, 13 |
| `ffi-callback-slot-reuse` (old key after reuse panics; the new handler is not called) | rule 12 |
| `ffi-callback-drop-inside` (token dropped by its own callback; later statements read `this`; `dispose` prints after return) | rule 14 |
| `ffi-callback-reentered-panics`, `ffi-callback-reentered-readonly` | rule 13 depth |
| `ffi-callback-foreign-thread-panics` | rule 13 thread |
| `ffi-callback-post` (thread posts N; handler sees N in order on the main worker), `ffi-callback-post-overflow` (`dropped` count), `ffi-callback-post-after-drop` | rule 16 |
| `ffi-callback-exit-closed` (fixture fires from `atexit`; nothing runs, exit 0) | rule 20 |
| `ffi-callback-leak-reported` (test build, a token left in a never-freed place; one leak line naming the `reserve` site) | rule 20 |
| `ffi-callback-other-allocator` (reserved under one allocator, dropped under another `context.allocator`; `General` reports no foreign free) | decision 7 |
| `ffi-hosted-turn` (fixture loop blocks on a condition variable; a fiber sleeps 10 ms and reads a child pipe; the fixture counts loop iterations and the count is bounded by the number of wakes) | rules 21, 22 |

**Leak test under the memory-leaks gate**
- `bounds/ffi-callback-no-leak`, plus a `bound: ` block in `src/driver/bounds.byn` so `--only 'bound: '` picks it up.
- It runs 1,000,000 reserve, arm, fire, drop cycles for each of the unregister, notify and once shapes.
- Pass: the slot high-water mark stays at 1 and peak RSS growth stays under a fixed bound.
- Break test: make the fixture's notify a no-op (the swift-cross-ui bug). The block must then fail.

## (e) Problems in the decided design

1. **"Nothing can dangle" was read as "nothing can leak".** The index needs a generation and an owning token. That is §9.6 `Pool`/`Handle` (T3.9, "wait for a demonstrated need"); this is the need. Build T3.9 first or give the runtime a private table.
2. **Option C's FFI story assumes the trampoline can reach the app's table.** A C callback has no `ref App`. A mutable module-level `var` must be `Atomic`, `Mutex` or `@threadLocal` (spec line 702 on `dev`), all 027 phase 2 or 3. So in 0.5 the registry is the only place callback state can live, and handler objects are mandatory for FFI, not optional.
3. **A handler moved into the registry is unreachable from safe code.** The app can only see its effects through whatever the handler owns. The registration needs a borrow accessor for when the depth is 0, or a non-parking `trySend` on `Sender<T>` for the pull model, because a callback cannot suspend and §13.6 `send` parks. Neither exists.
4. **"No closure thunks" still needs one static trampoline per C signature.** They are hand-written by the binding author, and the `PostKey` one is C in the runtime. This should be said so that nobody budgets zero.
5. **Replace-style setters are not closed by the token alone.** For `glfwSetKeyCallback` or `sqlite3_trace_v2`, `site = newRegistration` registers the new one and then drops the old, whose unregister (set to null) clears the new callback. The fix is a `replace(move handler)` on the registration that swaps the handler in the same slot with no C call. Bare reassignment stays a hazard I cannot make a compile error; this needs an owner decision.
6. **AppKit delegates and target-action are not function pointer plus `void*`.** Lawh's stated need requires Objective-C runtime class registration, with the key in an ivar. Same registry, separate spec.
7. **APIs with no user-data argument** (`signal`, `atexit`) can only take stateless functions under rule 4. That is correct but should be stated as a limit.
