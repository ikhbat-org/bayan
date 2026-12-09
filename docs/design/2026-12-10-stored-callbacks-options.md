# Stored callbacks and closures: design options

Snapshot: 2026-12-10; not maintained.

Status: proposal. Nothing here is decided until the owner picks an option and answers the questions at the end.
No compiler code or spec text changed with this doc.

## 1. The need

Two consumers keep a piece of code now and call it later:

- **Lawh** (private UI kit): a node table where each node may carry a click, key or change handler, called when the
  event loop sees the event. Handlers often need state: the node's id, a label, a counter.
- **Midad** (editor): an LSP client over a child process. A request is sent, and the code that handles its reply is
  kept in a `Map<i64, …>` keyed by request id until the reply arrives. Timer callbacks (debounce, autosave) have the
  same shape.

Both need a handler **stored in a struct field, a `List` or a `Map`**, called after the creating function returned,
possibly **capturing state**.

## 2. What the spec says

- §3.16: "A stored lambda is non-capturing (a function pointer) or an explicit `dyn (A -> B)` allocated from
  `context.allocator`." `move () => …` moves captures in. A stored function type's `uses` is an upper bound.
  Stored function fields are named for their role (`handler`, `pricer`), never `onX`.
- §14: a function-typed parameter with no `uses` is effect-polymorphic, **unless the callee stores it**; then it
  takes the bound of the place it is stored in (`Event<T>.subscribe`). Stored types are bounds; exceeding one is
  BYN6005.
- §16.1: `Event<T>.subscribe(ref this, by (T -> void) handler)` stores the handler; "the subscribed lambda must own
  its captures (move captures); a borrowing handler is BYN2825". `subscribe` allocates one slot; a `Subscription`
  stores its allocator. So the spec already promises **owned, capturing, stored closures** for events.
- §3.15: `dyn ref IShape` / `dyn IShape` for dynamic dispatch "through a fat pointer (no allocation)".
- §9.4 rule 8: a struct that holds a borrow is bound to the borrow's region and cannot outlive it.
- §18 (not in 0.4): "Callbacks from C onto fibers switch to the thread stack. A panic in a callback aborts." Nothing
  on how a Bayān function value becomes a C function pointer.
- Appendix A: no GC tier, no inheritance, one spelling per construct. Appendix B defers effect variables. Nothing
  here re-proposes those.

## 3. What 0.5 implements today

"0.5" here is the current development line, `bayan 0.4.4-dev` (`VERSION`). The compiler was built from the C seed
(`cc -std=c11 -O1 … bootstrap/bayan.c bootstrap/bayan-rt.c -lm`) and each claim marked **run** was checked with
`bayan run` on a probe. The probe sources are kept as text in
`docs/design/assets/2026-12-10-stored-callbacks-options/` (`pNN-*.byn.txt`); the claims marked **read** come from
reading `src/` and `tests/cases/` only.

| # | Form | Today | Evidence |
|---|---|---|---|
| 1 | Function-typed parameter, lambda, `it`, named function as value | works | **run**: `tests/cases/run/lambda-non-capturing.byn`, `run/lambda-captures.byn`, `run/lambda-named-function.byn` are golden run cases |
| 2 | Function-typed local with a `uses` bound | works; a value beyond the bound is BYN6005 | **run** `p11` (BYN6005 on `let g: string -> void = greet` where `greet` uses `console`); `tests/cases/diag/lambda-effects.diag` |
| 3 | Function type as a field, property, return, constant, optional, `List`/`Map`/array/span/tuple element, type argument, union or error payload | BYN2822 "a function type is not supported as … yet" | **run** `p01` (field), `p02` (`List`, `Map` value), `p05` (constant); `tests/cases/diag/function-type-placement.diag`, `function-type-placement-declarations.diag`, `function-type-inferred-element.diag`; check in `src/semantics/declare.byn`, `declare2.byn`, `binder.byn` (`functionTypeNotHere`) |
| 4 | Lambda outside a function body (`const h: Handler = s => …`) | BYN2822 on the type, then BYN2218 on the lambda | **run** `p05` |
| 5 | Capturing lambda kept past its frame (assigned to an outer local in a loop, kept past an arena) | BYN3002 | **run** `p10`; `tests/cases/diag/lambda-escapes-region.diag` |
| 6 | Captures of `var`, `ref` parameters, `this` | BYN2821 | **read** `tests/cases/diag/lambda-capture.diag` |
| 7 | `move () => …` | BYN2782 "cannot move out of a fresh value" (the generic `move` help, not a stored-closure message) | **run** `p04`; `tests/cases/diag/lambda-move.diag` |
| 8 | `dyn (A -> B)` | not parsed: BYN1004 in a field ("expected a field, …, found `dyn`"); `isDynAt` accepts `dyn` only before `ref` or a type name | **run** `p03`; **read** `src/parser/types.byn` `isDynAt` |
| 9 | Function value representation | a code pointer plus an environment pointer; the environment is a tuple temporary in the creating frame, `-1` (none) for a non-capturing lambda or named function; nothing is allocated | **read** `src/emitter/lowerexpr.byn` (`.functionRef`, `.lambda` lowering); `tests/cases/run/lambda-capture-no-alloc.byn` |
| 10 | Function type with a `ref` parameter (`(ref App) -> void`) | BYN1001 "expected a parameter name, found `(`" | **run** `p17` |
| 11 | `dyn ref I` as a parameter, local, return, list element | works | **run** `tests/cases/run/dyn-ref-places.byn`, `run/dyn-ref-list-element.byn` |
| 12 | `dyn I` by value | BYN2809 "`dyn I` is not supported yet" | **read** `tests/cases/diag/dyn-by-value.diag`; **run** `p13`: `List<Owned<IClick>>` is BYN2816 (an interface is not a type) |
| 13 | `dyn ref I` as a struct field | BYN3001 "a struct field cannot hold a borrowed `dyn ref I`" | **run** `p08` |
| 14 | `List<dyn ref I>` as a local and as a struct field | accepted; the struct is bound to the referents' region (returning it is BYN3003); a `ref this` call through an element while the list is alive is BYN3004 | **run** `p09c` (prints both handlers), `p15` (field accepted), `p16` (BYN3003 on return), `p09b` (BYN3004) |
| 15 | Generic struct over a handler type (`struct Button<H> where H : IClickHandler { H handler }`) | works, monomorphized; one handler type per instance | **run** `p07b` |
| 16 | Union of actions stored in a `List`, dispatched by `switch` | works | **run** `p06` |
| 17 | `Map<i64, Pending>` of a union, LSP-style pending replies | works | **run** `p18` |
| 18 | `Panic.handler` (the one stored function today) | a named function works; a lambda is BYN2218 though §7.6 shows one | **run** `p19`; `tests/cases/run/on-panic-order.byn` |
| 19 | `Event<T>` | unknown type, BYN2002 | **run** `p12` |
| 20 | `extern c { … }` (§18) | not parsed (BYN1001 at `c`) | **run** `p14` |
| 21 | BYN2825 (borrowing handler stored) | reserved, no code in `src/` | **read** `docs/design/2026-12-04-diagnostic-code-taxonomy.md`; `grep -rn 2825 src` finds only a Unicode table |

So today a program can store **data** that says what to do (unions, typed indices, generic handler structs) but not
**code**: no function value of any kind survives its frame in a field or collection.

## 4. Options

All three keep the existing parameter and local rules (zero allocation, captures by copy, polymorphic effects) as
they are. They differ in what may be stored and how state travels with it.

Running example, the same in each option: a button that greets Aisha when clicked, and Midad's pending LSP replies.

### Option A: the spec as written, built in two stages

**What the user writes.** A field, element or map value of a function type. A non-capturing lambda or a module
function stores as is; a capturing one is a `dyn` function value, made by a `move` lambda.

```csharp
type ClickHandler = NodeId -> void uses console

struct Node {
    string label
    ClickHandler? clickHandler                          // stage 1: a function pointer
}

void greet(NodeId id) uses console => print("Salam, world!")

struct Lawh {
    List<Node> nodes
    List<dyn (NodeId -> void uses console)> extraHandlers   // stage 2: owned closures
}

void build(ref Lawh ui) uses alloc {
    ui.nodes.append(Node { label: "hello", clickHandler: greet })
    let name = "Aisha"
    ui.extraHandlers.append(move id => print($"Salam, {name}!"))   // `name` copied into a heap environment
}
```

```csharp
type ReplyHandler = dyn (Untrusted<string> -> void uses console, alloc)

struct LspClient {
    Map<i64, ReplyHandler> pending
}

void askHover(ref LspClient c, at i64 line) uses alloc, process, suspend fails IoError {
    let id = try c.send("textDocument/hover")
    c.pending[id] = move reply => showHover(reply, at: line)
}
```

**What the compiler adds.**

- Stage 1 (non-capturing). Lift BYN2822 for fields, returns, constants, optionals, collection elements, map values,
  type arguments and payloads when the stored value is a module function or a lambda with no captures. The value is
  static (§9.4 rule 7): it copies freely and lives anywhere. Lambdas in `const` initializers become legal. A
  capturing lambda or a function value of unknown origin at such a place is BYN2825 (reserved for exactly this),
  with the help "write `move` before the lambda and store a `dyn (…)`" once stage 2 lands. A function-typed
  parameter the callee stores is checked at each call site through the parameter summaries the region pass already
  keeps (`region-fixpoint-*` cases): passing a capturing lambda to it is BYN2825.
- Stage 2 (`dyn`). Parse `dyn (` as a function-type form; parse `move` before a lambda as a capture mode instead of
  BYN2782. A `move` lambda converts to `dyn (A -> B)` by allocating its environment from `context.allocator`; the
  value records its allocator (as `Subscription` does, §16.1 rule 9). A `dyn` value is `unique` (§3.11), so a
  struct, list or map holding one is too; dropping it frees the environment. Captures must own their data: a
  borrowed capture (a string slice, a span, a `dyn ref`) is BYN2825 with the `.copy()` fix. A non-capturing value
  converts to `dyn` without allocating. `Event<T>` (`std.event`) is then a library type over
  `List<dyn (T -> void …)>`.

**Memory and ownership.** Stage 1 owns nothing. Stage 2: one allocation per closure, freed by its owner's drop with
the allocator it was made with; no sharing, no counts. Captures are by copy or `move`, so a stored closure cannot
alias the creating frame (L014 extends naturally).

**Effects.** The stored type's `uses` is the bound; creating a closure beyond it is BYN6005 (the local rule, already
built). A call through a stored value has the bound's effects. Creating a `dyn` value `uses alloc`.

**FFI (§18).** A stage-1 value with a C-compatible signature lowers to a plain C function pointer. A stage-2 value
lowers to the usual C pair "function pointer + `void* userdata`": a generated trampoline takes the environment as
`userdata`. Handing either to C is `unsafe` like any pointer. A panic in the callback aborts, as §18 says.

**Cost.** Stage 1: about 4 tasks (placement lift with BYN2825; stored-parameter summary; emitter and C type for
stored function values, including in generic instantiations and map values; goldens, `run/` and `diag/` cases,
laws). Stage 2: about 6 tasks (parser for `dyn (` and `move` lambdas; `dyn` type identity, `unique` inference and
drop; capture ownership checks; heap environment and allocator record in the emitter and runtime; effect bound on
creation; `std.event` on top). Roughly 10 tasks in all, stage 1 usable alone.

**Forecloses.** Nothing the spec does not already commit to. It fixes the closure cost model: one allocation per
capturing stored closure, move-only. A stored closure cannot mutate a caller's state through a capture; state that
changes lives in the owner (Lawh's node table) and reaches the handler as an argument or through a returned value.

### Option B: owned interface values as the stored form

**What the user writes.** A handler is a struct that conforms to a one-method interface; its state is its fields.
The collection holds owned dynamic values. Stage 1 of Option A is included for the non-capturing case.

```csharp
interface IClickHandler {
    void handle(ref this, from NodeId id) uses console
}

struct Greeter : IClickHandler {
    string name
    i64 times

    void handle(ref this, from NodeId id) uses console {
        times += 1
        print($"Salam, {name}! ({times})")
    }
}

struct Lawh {
    List<dyn IClickHandler> handlers
}

void build(ref Lawh ui) uses alloc {
    ui.handlers.append(Greeter { name: "Bilal", times: 0 })     // boxed from context.allocator
}
```

**What the compiler adds.** `dyn I` by value (§3.15 already names it; today BYN2809): a box allocated from
`context.allocator` holding the value and a vtable with a drop entry; `unique`; allowed as a field, element, map
value and optional. Calls through it use the existing `dyn ref` dispatch. `dyn (A -> B)` from §3.16 is not built
yet; when it is, it lowers to a compiler-made struct conforming to a one-method interface, so there is one runtime
mechanism.

**Memory and ownership.** One allocation per stored handler, freed by its owner. A `ref this` handler mutates its own
state in place (the counter above), which a by-copy closure cannot do.

**Effects.** The interface method's `uses` is the bound (§3.15, §14), already checked for conformers (BYN6005 in
`p07` before it was fixed).

**FFI.** Same trampoline shape as Option A stage 2, with the box as `userdata`.

**Cost.** About 6 tasks beyond stage 1: owned `dyn` layout and vtable drop, boxing conversion and `unique` inference,
placement in collections, region and move checks, emitter, cases. `§16.1` keeps its lambda `subscribe` only once the
lambda-to-object lowering is added (about 2 more tasks).

**Forecloses.** Short handlers stay verbose until `dyn (A -> B)` lands: each capturing handler is a named struct.
`Event<T>.subscribe(by: o => …)` as written in §16.1 waits for that lowering. It commits §3.15's "no allocation"
remark for `dyn IShape` to a boxed form (see *Spec gaps*).

### Option C: store data, not code (stage 1 only)

**What the user writes.** Only non-capturing function values are stored (Option A stage 1). State travels as data:
handlers return a message, and the owner's `update` applies it; pending work is a union in a map. This works today
except for the function-typed field itself (row 3).

```csharp
union Msg {
    greeted(string name)
    counted(i64 step)
}

struct Node<M> {
    string label
    (NodeId -> M)? clickHandler                   // stage 1: a function pointer returning a message
}

struct Lawh<M> {
    List<Node<M>> nodes
}

Msg greetAisha(NodeId id) => Msg.greeted(name: "Aisha")

struct App {
    Lawh<Msg> ui
    i64 total

    void update(ref this, by Msg msg) uses console {
        switch msg {
            case .greeted(let name): print($"Salam, {name}!")
            case .counted(let step): total += step
        }
    }
}
```

```csharp
union Pending {
    hover(i64 line)
    definition(string word)
}

struct LspClient {
    Map<i64, Pending> pending           // runs today: probe p18
}
```

**What the compiler adds.** Stage 1 of Option A only (about 4 tasks). No `dyn`, no heap environments.

**Memory and ownership.** Nothing new: messages and pending entries are ordinary values; state is in the owner's
tables (typed indices, §3.5).

**Effects.** A stored function type's bound; the effectful part runs in `update`, under the owner's declared effects.

**FFI.** Plain C function pointers only; a C API that wants `userdata` gets a typed index, not a pointer.

**Cost.** About 4 tasks.

**Forecloses.** No capturing stored closure in 0.5. `Event<T>` as §16.1 describes it (capturing `move` handlers)
cannot ship on this alone; an event with non-capturing handlers can. Library APIs shaped around messages tend to
stay that way even after closures arrive.

## 5. Recommendation

**Option A, staged: land stage 1 now, which is all of Option C; build stage 2 (`dyn (A -> B)`) with `Event<T>`.**

- Stage 1 is common to all three options, is the half of §3.16 that is cheapest and safest (static values, no
  ownership), and unblocks both consumers: Lawh's node table with message-returning handlers, Midad's pending map
  (which already works with a union).
- Stage 2 is what the spec already promises in §3.16 and §16.1; Option B would need §16.1's `subscribe` reworded
  or a second lowering, and makes the short case verbose.
- Mutable handler state, the one thing Option B does better, is served by keeping state in the owner and passing it
  in; if Lawh shows that is not enough, owned `dyn I` (Option B) can be added later without undoing either stage.

## 6. Questions only the owner can answer

1. **Scope for 0.5.**
   (a) Stage 1 only: non-capturing stored functions (Option C).
   (b) Stage 1 and `dyn (A -> B)` closures (Option A).
   (c) Stage 1 and owned interface values `dyn I` (Option B).
2. **How the compiler knows a stored value does not capture.**
   (a) Infer it: a function-typed parameter that the callee stores is recorded in the parameter's summary, and a
   call passing a capturing lambda is an error at the call site.
   (b) Only module-level named functions may be stored; no lambdas at all in stage 1.
   (c) Every stored function value must be written as `dyn (…)`, even a non-capturing one (no allocation for it).
3. **Copying a `dyn (A -> B)` value.**
   (a) Move-only (`unique`), like any owner.
   (b) Copyable with `.copy(to: alloc)`, which copies the environment.
4. **Can a stored closure change its own captured values between calls?**
   (a) No: captures are read-only; changing state lives in the owner.
   (b) Yes: a call through a stored closure needs write access to the place that holds it.
5. **`ref` parameters in function types (`(ref App, NodeId) -> void`).**
   (a) Not allowed; handlers return values (messages) instead.
   (b) Allowed, with the usual `ref` argument rules at the call through the value.
6. **`dyn I` by value (§3.15).**
   (a) Keep it in the spec, unbuilt, until a consumer needs it.
   (b) Build it as a boxed, move-only value (Option B).
   (c) Remove it from §3.15; dynamic values stay `dyn ref`.
7. **C callbacks (§18) and stored closures.**
   (a) Only non-capturing values cross into C; `userdata` is a typed index.
   (b) `dyn` values cross too, through a generated trampoline with the environment as `userdata`.

## 7. Spec gaps

Not edited in `docs/bayan-spec.md` or `docs/bayan-questions.md`; listed for the owner.

1. **How a `dyn (A -> B)` value is made.** §3.16 names the type and `move () => …` but not the conversion: is a
   `move` lambda at a `dyn` target the only way, does a plain copy-capturing lambda convert, and does a
   non-capturing value convert without allocating?
2. **Whether `dyn (A -> B)` is `unique`,** and which allocator frees it (the one at creation, as for
   `Subscription`, or the one at drop).
3. **"Stored" versus "parameter" for one type.** `A -> B` as a local may hold a capturing lambda, but as a field
   §3.16 says it is a function pointer. The spec does not say how a stored parameter (§14's escaping case) is
   detected for user functions other than `Event<T>.subscribe`, or how a call site learns that its argument will be
   stored.
4. **Mutable state in stored closures.** No rule says whether a call through a stored closure may change its
   captures; no `ref` capture exists for stored values.
5. **Function-type parameter modifiers.** §3.16 does not say whether `ref`, `move` or `out` may appear in a function
   type; today `(ref App) -> void` does not parse (row 10).
6. **`dyn IShape` by value "through a fat pointer (no allocation)"** (§3.15): an owned value of unknown size needs
   storage somewhere; the spec does not say where.
7. **`List<dyn ref I>`.** §3.15's self-hosting gaps say there is no `List<dyn ref I>`, but the compiler accepts one
   as a local and as a struct field, with region checks (rows 13–14). Either the text is stale or the field form is
   a hole: a plain `dyn ref I` field is BYN3001 while a list of them is not.
8. **C callbacks** (§18): no form for passing a Bayān function value to C, no rule on `userdata`, and nothing on a
   stored callback called from C on another thread.
9. **Fibers.** §9.4 rule 8 limits borrows crossing fibers; nothing says whether a stored `dyn` closure may be called
   on a fiber other than the one that made it (timer callbacks under `Io.Evented`).
10. **`Panic.handler` with a lambda.** §7.6 shows `Panic.handler = p => …`; the compiler gives BYN2218 (row 18).
    This is a compiler gap rather than a spec gap, noted here because it is the one stored function today.
11. **Missing reference.** The brief cites `docs/design/2026-12-08-editor-in-bayan-evaluation.md`; no such file
    exists in this branch or its history, so this doc takes Lawh's and Midad's needs from the brief alone.
