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

**FFI.** The cleanest of the three. A static function is a C function pointer. The user-data argument can be a typed
index (`i64`) into the app's table instead of a pointer, so the C side holds no Bayān pointer and nothing can dangle.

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
- Still open before the emitter task: the object records the allocator that created it (as `Subscription` does, §16.1 rule 9).
