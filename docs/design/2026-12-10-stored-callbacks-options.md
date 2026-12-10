# Stored callbacks and closures: design options

Snapshot: 2026-12-10; not maintained. Asked by the owner: how does a Bayān program store a callback to call later
(an event handler in a node table, a reply handler kept until an LSP response arrives, a timer callback)? This doc
lays out the options for the owner to pick one. Users: Lawh (a UI kit with a node table of handlers) and Midad (an
editor with an LSP client over child processes). Inputs: spec §3.15, §3.16, §9.4, §13, §14, §16.1, §18 and Appendix A;
`docs/bayan-library-tiers.md`; `docs/design/2026-12-08-editor-in-bayan-evaluation.md`; spec 023's plan (phase 3,
T3.1–T3.3); and the consumers' notes (Lawh `docs/design/2026-12-09-loom-what-to-borrow.md`, Midad
`docs/specs/001-buffer/001-plan.md`).

## Verdict

- **0.5 cannot store any function value.** A field, a list or map element, an optional, a union payload, an array, a
  return type or a constant of a function type is BYN2822. This holds even for a named function that captures nothing.
  `dyn (A -> B)` does not parse, and `move` lambdas are rejected.
- **0.5 can store the data that picks the code.** A union of actions kept in a `List` or `Map` and dispatched by
  `switch` runs today. So does a generic struct holding one concrete handler type (`H : IClick`).
- **Recommendation: option C now, then decide between A and B for handlers that hold state.** C means storing
  function values that capture nothing, plus `ref` parameters in function types. It is the first task of the spec as
  written (023 T3.1), it covers what both consumers need, and it rules nothing out.

## What 0.5 implements today

Built with `scripts/bootstrap-build.sh` (stage 1 reports `bayan 0.5.0`). Each probe is one `main.byn` in
`tmp/probes/<name>/`, run with `bayan run`. **Ran** means the probe was compiled or run. **Read** means the claim comes
from source or a golden case only.

| Construct | 0.5 result | Evidence | How |
|---|---|---|---|
| Function-typed parameter, lambda or named function passed in | works; captures by copy, no allocation | `tests/cases/run/lambda-non-capturing.byn`, `run/lambda-capture-no-alloc.byn` | read |
| Function-typed local, named function or lambda | works | probe `p9-noncapturing-local` prints both lines | ran |
| Stored type's `uses` is an upper bound | enforced: BYN6005 on a local and on an interface method | probes `p9` and `p1` before `uses console` was added (stage 0 build), `p3-dyn-field` | ran |
| Function-typed field | BYN2822 "not supported as a field yet" | probe `p1-field`; `diag/function-type-placement.diag` | ran |
| `List`, `Map`, optional, tuple, array, span, type argument, return of a function type | BYN2822 | `diag/function-type-placement.diag`, `diag/function-type-inferred-element.diag` | read |
| Union payload, error payload, constant, property of a function type | BYN2822 | probe `p11-union-fn`; `diag/function-type-placement-declarations.diag` | ran (union), read (rest) |
| Array table of named functions | BYN2822, plus BYN2019 "is a function, not a value" in an array literal | probe `p12-const-table` | ran |
| `ref` parameter in a function type, `(ref App, i64) -> void` | BYN1003 "expected a type, found `(`" | probe `p10-ref-param` | ran |
| State threaded through a value-returning function type, `(App, i64) -> App` | works | probe `p13-state-return` prints `2` | ran |
| `dyn (A -> B)` | BYN1005/BYN1001 parse errors | probe `p5-dyn-fn`; Q357 records it as BYN1001 at `(` | ran |
| `move () => …` | BYN2782 "cannot move out of a fresh value" | `diag/lambda-move.diag` | read |
| Capturing lambda that outlives its block or its arena | BYN3002, BYN3003 | `diag/lambda-escapes-region.diag` | read |
| Function value representation | `{code, env}` pair; env in the creating frame | `src/emitter/cprint/func.byn:31`, `src/emitter/cprint/expr.byn:880` | read |
| Union of actions in a `List` and a `Map`, dispatched by `switch` | works | probe `p2-union` prints `Salam, Aisha!`, `Salam, Bilal!`, `2` | ran |
| Generic struct holding one handler type, `Button<H> where H : IClick` | works (one handler type per list) | probe `p7-generic-field` prints `Salam, Bilal 3` | ran |
| `dyn ref IClick` field | BYN3001 "a struct field cannot hold a borrowed `dyn ref IClick`" | probe `p3-dyn-field` | ran |
| `List<dyn ref IClick>` of locals | works with a method without `ref this`; with `ref this`, BYN3004 "`a` is modified while `xs` still borrows it" | probe `p4-dyn-list` | ran |
| `dyn IClick` by value, `Owned<dyn IClick>` | BYN2809 "`dyn IClick` is not supported yet" | probes `p6-dyn-value`, `p8-owned-dyn` | ran |
| `Event<T>`, BYN2825 | not built (spec-only, §16.1) | 023 plan T3.5, T3.6 | read |
| C callbacks (§18) | not built; `extern` is spec-only | `docs/STATUS.md`; `feat/023-ffi` in progress | read |

Spec 023's plan already lists the spec-as-written work: T3.1 (stored function types, BYN2822 lifted), T3.2 (`ref`
and `move` captures, BYN2782 lifted) and T3.3 (heap `dyn (A -> B)`).

## What the consumers need

- **Lawh:** a node table where each node names its handler. Lawh has already chosen pull-model events with no
  callbacks from the platform (loom review, "Single-threaded apartment, pull-model events, no callbacks"). Its markup
  lowering passes the children block as a borrowed closure, which 0.5 supports as a parameter.
- **Midad:** a reply handler kept from request to response, keyed by the request id. Midad already wanted to store a
  clock object and could not ("Bayān 0.4.4 has no stored function values or interface fields", 001 plan).
- **Both, once FFI lands:** C callbacks (AppKit delegates, a tree-sitter read callback, timers). In C these are a
  function pointer plus a `void*` user-data argument.

## Option A: the spec as written (stored function values, `move` captures, `dyn (A -> B)`)

**What the user writes.**

```csharp
type Clicked = i64 -> void uses console

void greet(i64 n) => print($"Salam, world! {n}")

struct Button {
    string label
    Clicked clicked                                   // captures nothing: a function pointer
}

struct Row {
    string label
    dyn (i64 -> void uses console) clicked            // may capture: owns its environment
}

void main() {
    let b = Button { label: "greet", clicked: greet }
    b.clicked(1)
    var rows = List<Row>()
    let name = "Aisha"
    rows.append(Row { label: "greet", clicked: move n => print($"Salam, {name}! {n}") })
    rows[0].clicked(2)
}
```

**What the compiler must add.**

- A plain function type in any stored place (field, `List`/`Map` element, optional, union payload, array, constant,
  return) accepts only values that capture nothing. A capturing lambda there is an error, with a fix that points to
  `dyn`.
- `move` lambdas: captures move into the closure. A capture must own its data or be static; a borrowed `string` or
  span needs `.copy(to:)` (§9.4 rule 3).
- `dyn (A -> B)`: the parser accepts `dyn` before a parenthesized function type. The environment is allocated from
  `context.allocator`. The value is `unique`, records its allocator (as §16.1 rule 9 does for `Subscription`), and
  frees the environment on `dispose`.
- Emitter: a `{code, env, drop}` triple for `dyn`; `{code, null}` for a stored function value that captures nothing.
- `Event<T>` (§16.1) is then built on `dyn`.

**Memory and ownership.**

- A non-capturing value is static (§9.4 rule 7) and copies freely.
- A `dyn` closure is one heap allocation per closure and moves like any `unique` value. Captured state is a copy and
  immutable, because captures are by copy (§3.16, spec 007 subset).
- A handler that counts clicks keeps the counter outside the closure (in the app) or needs mutable captures, which
  the spec does not define (Spec gaps 4).

**Effects.** The stored type's `uses` is the bound (§14). BYN6005 already enforces this on locals, so the same check
extends to fields and elements. Calling a stored value has the bound's effects.

**FFI (§18).**

- A non-capturing value maps to a C function pointer when its signature uses only C types.
- A `dyn` closure maps to C as a trampoline function pointer plus its environment pointer as the user-data argument.
- The environment must outlive C's copy of the pointer, which is an `unsafe` promise. "Callbacks from C onto fibers
  switch to the thread stack" applies unchanged.

**Cost.** 023 T3.1–T3.3 plus the `Event<T>` tasks it unlocks (T3.5, T3.6): roughly 6–9 worker tasks. Of these, 2–3 are
semantics (placement, region, capture ownership), 2–3 are emitter and runtime (env layout, drop, no-leak gate), and
the rest are diagnostics and golden cases.

**What it forecloses.** Nothing in the spec. It commits Bayān to two kinds of stored callback to teach: plain
function values and `dyn` closures. It also commits to closures as the way to store state with code.

## Option B: storable function values plus owned interface objects (no `dyn (A -> B)` yet)

**What the user writes.** State is a named struct, and code is an interface method.

```csharp
interface IClick {
    void click(ref this, i64 n) uses console
}

struct Counter : IClick {
    string name
    i64 count

    void click(ref this, i64 n) {
        count += n
        print($"Salam, {name}! {count}")
    }
}

struct Row {
    string label
    Owned<dyn IClick> handler
}

void main() {
    var rows = List<Row>()
    rows.append(Row { label: "count", handler: Owned(Counter { name: "Bilal", count: 0 }) })
    rows[0].handler.click(1)
}
```

**What the compiler must add.**

- The non-capturing half of option A.
- `Owned<dyn I>`, which lifts BYN2809 for the owned case. It needs a conversion from `Owned<S>` where `S : I`.
- A vtable that also carries `drop` and size.
- Calls through `Owned<dyn I>` with `ref this` on a list element.
- `dyn (A -> B)` can be added later as compiler sugar: a lambda becomes a hidden struct holding its captures, with one
  `invoke` method.

**Memory and ownership.** One heap allocation per handler, freed by `Owned`'s `dispose` (existing rules). State is
mutable through `ref this`, which follows the borrow rules already built. No capture analysis is needed.

**Effects.** The interface method's `uses` is the bound (§3.15, §14). It is enforced today: BYN6005 in probe
`p3-dyn-field`.

**FFI.** Same as `dyn` in A. The trampoline calls the vtable method, and the user-data argument is the `Owned`
payload pointer.

**Cost.** The non-capturing tasks of C (below), plus `Owned<dyn I>` (semantics, vtable drop, emitter, no-leak gate):
roughly 5–7 worker tasks. Each task is less risky than in A, because dispatch through `dyn ref` already exists
(`run/dyn-ref-*.byn`).

**What it forecloses.** Nothing permanently. In the meantime, §16.1's `subscribe(by: o => …)` example cannot be
written as shown. `Event<T>` would take an `Owned<dyn IHandler>` until `dyn (A -> B)` exists, or wait for it.

## Option C: storable non-capturing function values; state stays data

**What the user writes.** The handler is a static function. Its state lives in the app's tables and is reached
through a `ref` parameter or a typed index.

```csharp
struct App {
    i64 total
    List<Row> rows
}

type Clicked = (ref App, i64) -> void uses console

struct Row {
    string label
    Clicked clicked
    i64 amount
}

void add(ref App app, by i64 n) {
    app.total += n
    print($"Salam, Aisha! {app.total}")
}

void main() {
    var app = App { total: 0, rows: List<Row>() }
    app.rows.append(Row { label: "add", clicked: add, amount: 2 })
    let row = app.rows[0]
    row.clicked(ref app, row.amount)
}
```

Midad's reply table needs only what 0.5 already runs (probe `p2-union`): a `Map<i64, Pending>` from request id to a
`union Pending { hover(i64 offset) … }`, dispatched by `switch` when the response arrives. A fiber per request waiting
on a channel is the other shape that needs no stored code (§13.6). This one was read only and not probed.

**What the compiler must add.**

- Lift BYN2822 in every stored place for values that capture nothing (named functions and lambdas without captures).
  A capturing lambda stored there gets the existing BYN3002 region error, or a dedicated code whose fix says "keep the
  state in data".
- Allow a named function as an element of an array literal (BYN2019 today, probe `p12`), so static handler tables
  work.
- Add `ref` (and `out`) parameter modifiers in function types (BYN1003 today, probe `p10`). Without them every handler
  copies the state in and out (probe `p13` works, at the cost of a copy).

**Memory and ownership.** No allocation and no new ownership rule. A function value that captures nothing is static
(§9.4 rule 7), so it copies freely and can go in `const` tables. All state is ordinary data under the existing rules.

**Effects.** Same as A for plain function types. This check already runs on locals.

**FFI.** Superseded by *Spec text (owner picks, round 2)* below: a C trampoline has no `ref App` and 0.5 has no
mutable module-level storage, so an app-owned table cannot be reached from C; the user data is a generation-checked key
into a runtime registry instead. Original text: The cleanest of the three. A static function is a C function pointer.
The user-data argument can be a typed index (`i64`) into the app's table instead of a pointer, so the C side holds no
Bayān pointer and nothing can dangle.

**Cost.** Roughly 3–4 worker tasks: placement and region (semantics), emitter of function values in fields, containers
and const data, `ref` in function types (parser, types, calls), and the diagnostic and golden cases. The placement and
region work is 023 T3.1, so it is not throwaway.

**What it forecloses.** Nothing, because it is the first stage of A and of B. Until one of them lands, a handler cannot
carry state of its own. Code written in this style stays valid afterwards.

## Recommendation

Do **C now**, as 023 T3.1 plus `ref` parameters in function types.

- It unblocks Lawh's handler table and Midad's reply and clock tables with no allocator or ownership design.
- It gives the FFI work (`feat/023-ffi`, coordination item 4, "function-pointer types") the function-pointer type it
  needs, with the typed-index user-data convention.
- Lawh's chosen design (pull-model events) and Midad's request table are both "state as data", so C fits how the
  consumers already plan to write code.

Decide **A vs B** for handlers that hold state after a consumer has code that C makes worse. Take `Event<T>` with it,
since §16.1 depends on the answer.

## Questions for the owner

1. **How should a stored handler hold state of its own?**
   (a) a closure, `dyn (A -> B)` with `move` captures, as §3.16 says;
   (b) an object, `Owned<dyn I>` with a struct and an interface method, with `dyn (A -> B)` later defined as sugar for
   it;
   (c) it does not; state stays in the app's data, and the handler is a plain function.
2. **When should this be built?**
   (a) C now, the rest when a consumer asks;
   (b) all of 023 T3.1–T3.3 together in phase 3, as planned;
   (c) nothing until FFI lands, with consumers using unions and `switch` meanwhile.
3. **Should a function type take `ref` parameters?**
   (a) yes, `ref` and `out`, like any parameter;
   (b) only `ref`, and only as the first parameter (the state);
   (c) no; a handler returns the new state.
4. **What does copying a `dyn` closure (or an `Owned<dyn I>`) mean?** Asked only if 1 is (a) or (b).
   (a) it is `unique`: it moves, and copying is BYN2780;
   (b) `.copy()` copies the environment into an allocator;
   (c) copies share one reference-counted environment.
5. **What does C get as the user-data argument of a callback?**
   (a) a typed index only, never a Bayān pointer;
   (b) a pointer to a Bayān value, handed over in `unsafe`;
   (c) a closure's environment pointer, which the runtime keeps alive until the C side unregisters it.

## Spec gaps

1. §3.16 says "a stored lambda is non-capturing (a function pointer)" but does not say how the checker tells. Either
   a stored plain function type accepts only capture-free values, or a separate type is needed.
2. Function types do not say whether parameters take `ref`, `out` or particles. 0.5 rejects `ref` (BYN1003).
3. `dyn (A -> B)` has no copy rule, no rule for which allocator frees it, and no rule for whether `dyn` applies
   through a `type` alias (`dyn Clicked`).
4. A stored closure has no way to hold mutable state. Captures are by copy, and `ref` captures of a `var` cannot
   outlive the frame. The spec does not say whether `move` captures of a `var` are mutable inside the closure.
5. §3.15 calls `dyn IShape` "a fat pointer (no allocation)" but does not say who owns the pointee. 0.5 rejects it
   (BYN2809).
6. §18 does not say how a Bayān function is passed to C as a callback: function-pointer types in `extern`, the
   user-data convention, and how long a closure's environment lives while C holds it.
7. §18 says callbacks switch to the thread stack. It does not say whether a callback may `suspend`, or whose `uses`
   bound applies to it.
8. Function values have no equality rule, so a handler cannot be found again to remove it. `Event<T>` avoids this
   with `Subscription`, but a plain handler table cannot.

## Owner decisions (2026-12-10)

After a follow-up round with Neon and Opus:

- Q1, Q2: build C and B now (stored non-capturing functions, `Owned<dyn I>` with a vtable that carries `drop`). `dyn (A -> B)` closures come later as sugar lowered onto B, when a consumer has many one-off stateful callbacks.
- Q3: (a), with one addition: a lambda repeats the modifier, `(ref app, n) => app.total += n`; BYN1001 is lifted for `ref` and `out` on lambda parameters only. `out` needs a definite-assignment check for lambda bodies.
- Q4: (a), `unique`.
- Q5: (a), a typed index only. Neither `dyn` form crosses into C, so no closure thunk is needed; the FFI paragraphs under options A and B no longer apply.
- Still open before the emitter task: the object records the allocator that created it (as `Subscription` does, §16.1 rule 9). Decided in round 2 (below): it does.

## Spec text (owner picks, round 2)

Owner decisions of 2026-12-10, round 2, written as text to paste into `docs/bayan-spec.md` after approval. Inputs:
`assets/2026-12-10-callbacks-fable-proposal.md` (rules and tests) and `assets/2026-12-10-callbacks-neon-reconcile.md`
(judgement and the inconsistencies fixed below). Every name here (`Callbacks`, the key types, `CallbackNotify`,
`Reserved`, `Registration<U>`, `IPost<P>`, `trySend`, `Io.Hosted`, `IHost`, `Io.turn`) is new; none exists in 0.5.

### Decisions

- Round 1 stands: callbacks are option C plus B. A handler that holds state is an `Owned<dyn I>`; closures come later
  as sugar lowered onto B.
- Round 2 adopts Fable's rules (proposal, sections (a) and (b)), with the three fixes below. In short: one registry
  owned by the runtime; `reserve` returns a `Reserved`, and arming it returns a `Registration<U>`; keys carry a
  generation, an unexpected mismatch panics, and a tombstone returns `else:`; the C lifecycle shape is the key type
  (`ScopedKey`, `UnregisterKey`, `NotifyKey`, `OnceKey`, `PermanentKey`, `PostKey<P>`, plus `CallbackNotify`); a depth
  counter defers the handler drop, and a nested `ref this` call panics; handlers run on the owner thread only, and
  `PostKey` marshals from other threads; the registry closes at exit with a leak report and no `dispose`; `Owned`
  records its allocator and the tokens borrow its region; `Io.Hosted` runs fibers inside a host loop through `wake()`
  and `Io.turn()`.
- (e)1: the registry is a private runtime table. It does not wait for, or build on, §9.6 `Pool`/`Handle` (023 T3.9).
- (e)3: a handler reaches the app by `trySend` on a channel (new, below). A borrow accessor usable at depth 0 is later,
  if a consumer needs one.
- (e)5: `Registration<U>` gains `replace(move handler)`, which swaps the handler in its slot and calls no C function.
  Reassigning a variable that holds a registration is a documented hazard, not an error.

Consequences and limits (no decision needed):
- (e)2: in 0.5 the registry is the only place callback state can live. A C trampoline has no `ref App`, and a mutable
  module-level `var` needs `Atomic`, `Mutex` or `@threadLocal` (027 phases 2 and 3). Handler objects are therefore
  required for stateful FFI callbacks, and option C's app-table FFI paragraph is superseded.
- (e)4: no closure thunks, but one static trampoline per C callback signature, written by the binding author. The
  `PostKey` trampoline is C in the runtime. Budget both.
- (e)6: AppKit delegates and target-action need Objective-C class registration with the key in an ivar. They use the
  same registry and keys under a separate macOS spec. Lawh's app API is pull-model; its platform backend still
  receives OS callbacks and queues them, which is where these rules apply.
- (e)7: a C API with no user-data argument (`signal`, `atexit`) takes only stateless functions (rule 4).

### Inconsistencies fixed

1. **`PostKey<P>` and notify.** Fable's rule 3 allows `CallbackNotify` only with `NotifyKey`, while the shape table
   says a `PostKey` arms "as Unregister or Notify", and rule 8 does not mention `PostKey`. Resolved the narrow way: a
   `PostKey<P>` is always unregister-shaped. It arms like `UnregisterKey` (rule 8), `CallbackNotify` beside it is an
   error (rule 3), and no seventh key type is added. A foreign-thread API that reports teardown only through a
   destroy-notify cannot be bound yet. Its notify would arrive on a foreign thread, where release cannot run (rule 15).
   Recorded as a limit.
2. **Release while depth > 0.** Fable's rule 10 takes a slot to free at once, and rule 14 defers the handler drop.
   Resolved by naming the slot states (rule 6) and adding `draining`. A release at depth above 0 advances the
   generation, so the old key is stale at once, but leaves the slot `draining`, with the handler alive. Only the
   outermost return drops the handler and frees the slot. A slot is reused only from `free`.
3. **Key layout on 32-bit targets, and `i64` user data.** Round 1 said the user data was an `i64` index; Fable says a
   pointer-sized `void*` with a 32+32 split on 64-bit targets only. Resolved: the key is pointer-sized (`void*`), never
   `i64`. On a 64-bit target it is a 32-bit index and a 32-bit generation. On a 32-bit target it is a 16-bit index and
   a 16-bit generation, so at most 65,535 slots exist at once. In both layouts the generation starts at 1, and a slot
   whose generation reaches the maximum is retired, never reused. A `reserve` with no free or new slot left panics
   `callback registry full`. Retired slots cost one slot header each, a bounded amount.

### §18.1 Callbacks from C (draft)

1. A function type may be the type of a parameter of an `extern c` function. Its parameters and return are C types or
   key types; it has no `fails`, and its `uses` has no `suspend`. The argument is a named function or a lambda that
   captures nothing (§9.4 rule 7).
2. A key type (`ScopedKey<I>`, `UnregisterKey<I>`, `NotifyKey<I>`, `OnceKey<I>`, `PermanentKey<I>`, `PostKey<P>`) is
   pointer-sized, is C `void*` and is never null. `I` is the handler's interface. Only the registry makes a key. A key
   has no operators and converts only through `bitcast` in `unsafe`. A key type may appear only in an `extern`
   signature, in a trampoline's parameters, and in `std.ffi`.
3. An `extern` function with a function-typed parameter that mentions a key type has exactly one parameter of that same
   key type: the user data. It has exactly one `CallbackNotify` parameter when the key is a `NotifyKey`, and none
   otherwise (a `PostKey<P>` included).
4. A function-typed parameter that mentions no key type is stateless: nothing is registered and nothing is owned.
5. `CallbackNotify` is C `void (*)(void*)`. Its only value is `Callbacks.notify`. It is not optional.
6. The program has one registry, owned by the runtime. Slots never move and are not allocated from
   `context.allocator`. A slot holds a generation, a state, the registering worker thread, a call depth, the handler
   and the handler's allocator. Its state is one of: `free`; `live`; `closing` (its `Registration` is being dropped,
   and C may still call); `tombstone` (a `OnceKey` whose handler is dropped, waiting for C's one call); `draining`
   (released at depth above 0, handler alive until the outermost return); `retired`.
7. `Callbacks.reserve(move handler)` moves an `Owned<dyn I>` into a `free` slot, makes it `live`, and returns a
   `unique` `Reserved` carrying the key. Dropping a `Reserved` releases its slot.
8. Arming consumes a `Reserved`:
   - For `UnregisterKey`, `NotifyKey` and `PostKey<P>` it takes a plain value `U` and a stored function `U -> void`
     (the C unregister) and returns a `unique` `Registration<U>`.
   - For `OnceKey` the unregister function is optional (a cancel).
   - `permanent()` consumes a `Reserved` of a `PermanentKey` and returns nothing.
   - A `ScopedKey` is never armed.
9. Dropping a `Registration` whose key is stale does nothing. Otherwise the slot becomes `closing`, the unregister
   function is called with `U`, and then by shape:
   - `UnregisterKey`, `PostKey<P>`: the slot is released, and queued posts are discarded.
   - `NotifyKey`: nothing more; `Callbacks.notify` releases it, which may already have happened inside the unregister
     call.
   - `OnceKey` with a cancel function: the slot is released.
   - `OnceKey` without one: the handler is dropped and the slot becomes a `tombstone` until C calls once.

   A `closing` slot still dispatches calls to its handler, because C may call back during the unregister (GLib runs
   the destroy-notify inside `g_source_remove`).
10. Release is the only operation that drops a handler. Once per generation it adds one to the generation, so the old
    key is stale from then on. Then, at depth 0, it drops the handler through its vtable `drop`, frees it with the
    recorded allocator and makes the slot `free`. At depth above 0 it makes the slot `draining` instead (rule 14).
    Releasing a stale key does nothing, in every build mode.
11. `Callbacks.notify` releases its key. A `OnceKey` slot is released when its call returns.
12. Key layout: on a 64-bit target a 32-bit index and a 32-bit generation; on a 32-bit target 16 and 16. The
    generation starts at 1. A slot whose generation reaches the maximum becomes `retired` and is never reused. A
    `reserve` with no slot left panics `callback registry full`.
13. A trampoline reaches its handler only through `Callbacks.call(key, else: v, h => …)`. In every build mode it
    checks, in order:
    - Registry closed: returns `v`.
    - `tombstone`: returns `v`, and frees the slot.
    - Generation mismatch: panics `callback on a released registration`.
    - Calling thread is not the slot's thread: panics `callback on a foreign thread`.
    - Depth above 0 and the method takes `ref this`: panics `callback re-entered`.

    It then adds one to the depth, calls `h` with the handler, and subtracts one. A method with a read-only `this` may
    re-enter.
14. A release at depth above 0 defers the handler drop until the depth returns to 0, at which point the slot becomes
    `free`. The unregister call of rule 9 is not deferred.
15. `Reserved` and `Registration<U>` are not `ISendable`, and are dropped on the registering worker. Release runs only
    on that worker.
16. A `PostKey<P>` handler implements `IPost<P>` (`void receive(ref this, P value)`). Its trampoline is supplied by the
    runtime. `P` is a `@cLayout` struct with no pointer field. On any thread, the trampoline reads the slot's
    generation atomically, copies `P` into the owning worker's inbox, wakes the scheduler (`byn_sched_wake`), and
    returns to C the constant given at `reserve`.
    - The inbox capacity is given at `reserve`. A post to a full inbox is dropped and counted in
      `registration.dropped`.
    - The handler runs on the owning worker, in arrival order.
    - A queued post whose key is stale is discarded. The inbox belongs to the slot and is never freed while the
      registry is open, so a post that races a release is queued and discarded, or refused, and never touches freed
      memory.
17. A handler never runs on a thread other than its slot's thread.
18. An `extern` call that passes a function has the `uses` of that parameter's function type, and the passed
    function's effects must be within it (BYN6005). A panic in a callback aborts (§18).
19. `Reserved` and `Registration<U>` borrow the region of the handler's allocator (§9.4 rules 3, 6 and 8): they cannot
    outlive an arena, and `arena.reset()` is an error while one is live. `permanent()` requires a handler whose
    allocator lives as long as the program. `Owned<T>` records the allocator that made it, and release frees with it
    whatever `context.allocator` is at the time (as §16.1 rule 9).
20. At exit, and on abort, the registry closes before anything else is torn down. No unregister function and no
    handler `dispose` runs at exit. In debug builds and tests, each live slot that is not permanent is reported as a
    leak with its `reserve` location (a test with one fails, §9.2); tombstones are reported separately.
21. `registration.replace(move handler)` drops the slot's handler and puts the new one in the same slot, under the
    same key and generation. It calls no C function. At depth above 0 the old handler's drop is deferred as in rule 14.
    The handler type must be the registration's `I`. For a C setter that replaces the previous callback
    (`glfwSetKeyCallback`, `sqlite3_trace_v2`), `replace` is the way to change handlers. Assigning a new
    `Registration` to a variable that holds one registers the new callback first and then drops the old one, whose
    unregister clears the new callback. This is a hazard the compiler does not catch.
22. `sender.trySend(move value)` returns `T?`. It returns `null` when the value is queued, and gives the value back
    when the channel is full. It fails `ChannelError.closed` when the receiver is gone. It never parks, is not a
    suspend point, and may be called outside a fiber on the worker that owns the channel's receiver, which is where a
    callback runs (§18: callbacks switch to the thread stack). It wakes a parked receiver.
23. `provide io: Io.Hosted(by: host) { … }` runs fibers only inside `Io.turn()`. `host` implements `IHost`
    (`void wake(this)`).
    - `host.wake()` may be called from any thread, and makes the host loop call `Io.turn()` on the owning thread.
    - `Io.turn()` never blocks. It runs runnable fibers up to a budget, and calls `host.wake()` if any remain.
    - The runtime's operating-system wait (descriptors and timers) runs on a runtime helper thread, which calls
      `host.wake()` when a descriptor is ready, a timer is due, or `byn_sched_wake` is posted. Nobody polls.
24. Under `Io.Hosted`, and whenever a registration is live, the every-fiber-parked panic of §13.1 does not fire.

Limits stated in the spec: a C API with no user-data argument takes only stateless functions (rule 4); a foreign-thread
API that reports teardown only by destroy-notify cannot be bound (rule 3); a handler cannot be read from safe code
except through what it sends (rule 22).

### Diagnostics

All codes `BYN2xxx (next free)`; each needs a `docs/diagnostics-allocated.txt` line and a `docs/diagnostics/` page.

| Name | Meaning | Rule |
|---|---|---|
| externCallbackType | A function type in an `extern` signature uses a non-C type, `fails` or `suspend` | 1 |
| externCallbackCaptures | A capturing lambda passed to an `extern` function; help: move the state into a handler object and `reserve` it | 1 |
| externCallbackUserData | A callback mentions a key type, but the function has no user-data parameter of that type, or more than one | 3 |
| externCallbackNotify | A `NotifyKey` without exactly one `CallbackNotify`, or a `CallbackNotify` with another key type (`PostKey<P>` included) | 3 |
| callbackArmWrongForm | A `Reserved` armed with the wrong form for its key (unregister function missing, or `permanent()` on a non-permanent key) | 8 |
| callbackPostPayload | A `PostKey<P>` payload that is not `@cLayout` or holds a pointer | 16 |
| callbackPermanentRegion | `permanent()` on a handler whose allocator's region is shorter than the program | 19 |
| callbackKeyOutsideFfi | A key type used outside an `extern` signature, a trampoline parameter or `std.ffi` | 2 |
| callbackReplaceType | `replace` with a handler whose type is not the registration's `I` | 21 |

Reused: BYN2780 (copying a token); BYN3002 and BYN3003 (a token outliving its arena, and `arena.reset()` while one is
live); BYN3217 or its 6xxx successor (a token crossing workers); BYN6005 (callback effects over the bound); an
ordinary type mismatch (the wrong key shape, or `null` or another function as `CallbackNotify`).

Runtime panics, in every build mode: `callback on a released registration`, `callback on a foreign thread`,
`callback re-entered`, `callback registry full`.

### Tests

Expected text is generated with `BAYAN_UPDATE=1` once the build lands, never typed by hand. The `run/` cases need a
small C fixture with one function per shape, plus `fire`, `fire_late`, `fire_nested` and `fire_on_thread`; it is
compiled through `build.addCSource`, which must be built first (libc has no portable user-data callback).

- `diag/`: `ffi-callback-non-c-type`, `ffi-callback-suspends`, `ffi-callback-fails`, `ffi-callback-captures`,
  `ffi-callback-no-user-data`, `ffi-callback-two-keys`, `ffi-notify-missing`, `ffi-notify-wrong-shape`,
  `ffi-notify-with-post` (fix 1), `ffi-notify-null`, `ffi-key-shape-mismatch`, `ffi-key-forged`,
  `ffi-key-outside-ffi`, `ffi-registration-copied`, `ffi-registration-outlives-arena`,
  `ffi-arena-reset-while-registered`, `ffi-permanent-from-arena`, `ffi-arm-wrong-form`, `ffi-arm-post-no-unregister`
  (fix 1), `ffi-callback-effect-over-bound`, `ffi-post-payload-pointer`, `ffi-replace-wrong-type`,
  `channel-try-send-suspend-free` (`trySend` in a function without `suspend` compiles; `send` there is the existing
  error).
- `run/`: `ffi-callback-scoped`, `ffi-callback-unregister-order`, `ffi-callback-notify-once`,
  `ffi-callback-notify-after-drop`, `ffi-callback-once-fired`, `ffi-callback-once-dropped-first`,
  `ffi-callback-stale-panics`, `ffi-callback-slot-reuse`, `ffi-callback-drop-inside` (rule 14),
  `ffi-callback-draining-not-reused` (fix 2: a `reserve` inside the callback that dropped its own registration gets
  another slot),
  `ffi-callback-reentered-panics`, `ffi-callback-reentered-readonly`, `ffi-callback-foreign-thread-panics`,
  `ffi-callback-post`, `ffi-callback-post-overflow`, `ffi-callback-post-after-drop`, `ffi-callback-exit-closed`,
  `ffi-callback-leak-reported`, `ffi-callback-other-allocator`, `ffi-callback-replace` (a GLFW-style setter: `replace`
  keeps the callback set; the old handler's `dispose` prints once), `ffi-callback-replace-inside` (`replace` from the
  running handler; old `dispose` after return), `ffi-callback-try-send` (the handler `trySend`s to a fiber that
  receives in order; a full channel gives the value back), `ffi-hosted-turn`, `channel-try-send` (no FFI: full,
  closed, wakes a parked receiver).
- Runtime C tests (`runtime/tests/`): `callbacks-registry.c` (state transitions of rule 6, including `closing` and
  `draining`; generation advance; stale release is a no-op), `callbacks-key-32.c` (the 16+16 layout built with the
  32-bit key macro: retirement at the maximum generation, `callback registry full`), `callbacks-post-race.c` (a
  foreign thread posting while the owner releases: no post runs after release, no freed memory touched; under TSan
  where available), `callbacks-close-at-exit.c`, `hosted-wake.c` (the helper thread calls `wake` once per readiness,
  `turn` never blocks).
- Leak bound: `bounds/ffi-callback-no-leak` with a `bound: ` block in `src/driver/bounds.byn`: 1,000,000 reserve, arm,
  fire, drop cycles per unregister, notify, once and post shape; slot high-water mark 1, peak RSS growth under a fixed
  bound. Break test: a no-op notify in the fixture makes it fail.

### Tasks for 023, in build order

Numbers are assigned when the tasks enter `docs/specs/023-spec-catch-up/023-plan.md`. Each depends on the ones above
it unless it says otherwise.

1. **Stored non-capturing function values** (T3.1 restricted to option C) and `ref`/`out` in function types and lambda
   parameters (round 1, Q3).
2. **`Owned<dyn I>`** (option B): conversion from `Owned<S>` with `S : I`, a vtable with `drop` and size, `Owned<T>`
   recording its allocator, and `ref this` calls on a list element. `bounds/owned-dyn-no-leak`.
3. **`Sender.trySend`** (rule 22), runtime and semantics, with `run/channel-try-send` and the `diag/` case. Independent
   of 1 and 2.
4. **FFI base**: T4.1 to T4.5 as planned, plus `build.addCSource` if it is not built (verify first).
5. **Stateless callback parameters** (rules 1, 4, 18): function-typed `extern` parameters, a C function pointer in the
   emitter, `externCallbackType`, `externCallbackCaptures`.
6. **Registry runtime** in C (rules 6, 10, 12, 14, 15, 20): slots, states, generations, both key layouts, depth, owner
   thread, close at exit, leak report. Runtime C tests `callbacks-registry.c`, `callbacks-key-32.c`,
   `callbacks-close-at-exit.c`.
7. **Key types and tokens** (rules 2, 3, 5, 7, 8, 9, 11): `std.ffi` key types, `CallbackNotify`, `Callbacks.reserve`,
   `Reserved`, `Registration<U>` and arming; the shape diagnostics. Needs 2, 5, 6.
8. **`Callbacks.call`** and the trampoline checks (rule 13), with the depth and `ref this` panic. The fixture and the
   `run/` shape cases land here.
9. **Region borrow** of tokens and `permanent()` (rule 19): BYN3002/BYN3003 reuse, `callbackPermanentRegion`.
10. **`Registration.replace`** (rule 21).
11. **`PostKey<P>`** (rule 16): the runtime trampoline, inbox, `IPost<P>`, `callbacks-post-race.c`.
12. **`Io.Hosted`** (rules 23, 24): `IHost`, `Io.turn()`, the helper-thread wait, the §13.1 exemption,
    `hosted-wake.c`, `run/ffi-hosted-turn`. Independent of 7 to 11.
13. **Leak bound** `bounds/ffi-callback-no-leak` and its break test, the diagnostic pages, and the spec paste.

Not in 023: closures as sugar on `Owned<dyn I>`, the depth-0 borrow accessor, Objective-C delegates (separate macOS
spec), handlers on foreign threads (after 027 phase 3).

### Questions left for the owner

**Decided 2026-12-10 (owner, Fable advising; Neon unavailable):** both (a). On 32-bit targets the 16-bit generation
caps a process at about 4.3e9 registrations in total before `callback registry full`, so
`bounds/ffi-callback-no-leak` (high-water mark 1 over 1,000,000 cycles) runs on 64-bit targets only. Review:
`docs/design/assets/2026-12-10-path-deps-round3-fable.md`.

1. **Foreign-thread APIs with a destroy-notify** (fix 1). (a) Not bindable yet; `PostKey` is unregister-shaped only
   (written above). (b) Add `PostNotifyKey<P>`, whose notify the runtime marshals to the owner like a post.
   Recommendation: (a) until a binding needs one; (b) adds a key type and a cross-thread release path.
2. **32-bit layout** (fix 3). (a) 16-bit index and 16-bit generation, retire at the maximum (written above). (b) No
   callbacks with state on 32-bit targets until one is needed. Recommendation: (a); it costs one macro and one
   runtime test, and keeps one rule set for every target.
