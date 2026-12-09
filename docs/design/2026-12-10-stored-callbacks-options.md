# Stored callbacks and closures: design options

Status: proposal to the owner; no compiler code. Pick an option and answer the questions at the end.
Snapshot: 2026-12-10, branch `claude/autocompact-250000-0q9hq9` (based on `dev` at 85a7c1023); not maintained.
Sources: spec §3.10, §3.11, §3.15, §3.16, §7.6, §9.3, §9.4, §14, §16.1, §18, Appendix A; `docs/bayan-library-tiers.md`; `docs/specs/007-lambdas/`; `src/parser/types.byn`, `src/semantics/{declare2,typeresolve}.byn`; `tests/cases/diag/`, `tests/cases/run/`.

The brief names `docs/design/2026-12-08-editor-in-bayan-evaluation.md`; that file is not in the repository (nor in the history of any branch this session can see). The needs below come from the brief.

## 1. The need

Two users store a handler now and call it later:

- **Lawh** (UI kit): a node table where each node keeps a click or key handler; the handler often needs state (which item, which document).
- **Midad** (editor): an LSP client over a child process. Each request keeps a reply handler in a map keyed by request id until the reply arrives; timers keep a callback until a deadline.

Three shapes cover both: a handler in a **struct field**, handlers in a **`List` or `Map`**, and a handler that **captures state**. A fourth, a C library calling back into Bayān (§18), appears once either kit binds a native toolkit.

## 2. What the spec says

- §3.16: a stored lambda is non-capturing (a function pointer) or an explicit `dyn (A -> B)` allocated from `context.allocator`; `move () => …` moves captures in; a stored function type's `uses` is an upper bound.
- §3.10: a stored function field is named with a noun for its role (`handler`, `pricer`), never `onX`.
- §14: a function-typed parameter with no `uses` is effect-polymorphic, except one the callee stores, which takes the bound of the place it is stored in. Stored function types, interface methods and event types declare an upper bound (BYN6005 beyond it).
- §9.4: a borrow cannot be stored past its region (rule 3); a struct holding a borrow is bound to its referent's region (rule 8); a struct holding a mutable reference is `unique`.
- §3.15: `dyn ref I` / `dyn I` give dynamic dispatch through a fat pointer, "no allocation".
- §16.1: `Event<T>` stores handlers; the subscribed lambda must own its captures (move captures), and a borrowing handler is BYN2825. A `Subscription` stores the allocator it was made with.
- §7.6: `Panic.handler` is a process-wide stored function (`type PanicHandler = Panic -> void uses console`).
- §18: callbacks from C onto fibers switch to the thread stack; a panic in a callback aborts. Nothing says how a Bayān function becomes a C function pointer.

## 3. What the compiler implements today

There is no 0.5 yet: the compiler on this branch reports `bayan 0.4.4-dev`. The probes were built with stage 0 (`cc -std=c11 … bootstrap/bayan.c bootstrap/bayan-rt.c`) and run from `tmp/cb/q/<probe>/main.byn` (not committed). **Run** means a probe or an existing golden was compiled on this branch; **read** means from source or tests only.

| Feature | Today | Evidence | How |
|---|---|---|---|
| Function type as a parameter, a `type` alias, a local | works; a capturing lambda passed as an argument works | `tests/cases/diag/function-type-placement.byn` (accepted positions); probe p02 prints `Salam, Aisha!` / `Salam, Bilal!` twice | run |
| Function type as a field, property, return, constant, union/error payload, type argument, optional, span, `List`/`Map` element, array, tuple | **BYN2822** "a function type is not supported as a field yet" | `tests/cases/diag/function-type-placement.diag`, `…-placement-declarations.diag`, `…-inferred-element.diag`; probes p01, p15; reported by `functionTypeNotHere` (`src/semantics/declare2.byn:803`) | run |
| A function-typed local's `uses` is an upper bound | works: `let h: string -> void = greet` where `greet` prints is BYN6005 | probe p02 (first try); `tests/cases/diag/effect-bound-exceeded.diag` | run |
| Capturing lambda kept past its frame or loop iteration | **BYN3002** "the lambda on line 6 does not live as long as `keep`" | probe p10 | run |
| `move () => …` | **BYN2782** "cannot move out of a fresh value" (the 0.4 placeholder) | `tests/cases/diag/lambda-move.diag`; probe p09 | run |
| Capture of `var`, `ref` parameter, `this` | **BYN2821**; a `unique` capture is BYN2780 | `tests/cases/diag/lambda-capture.diag` | run (golden) |
| `dyn (A -> B)` | **does not parse**: BYN1004 "expected a field … found `dyn`"; the parser takes only a named type after `dyn` | probe p07; `src/parser/types.byn:255` | run |
| `ref`/`move` parameter in a function type, `(ref Model, i64) -> void` | **does not parse**: BYN1001 in a parameter, BYN1003 in an alias | probes p20, p20b | run |
| Function value representation | `{fn, env}` pair; the environment is a struct in the creating frame; named functions get a thunk with an unused `env` | `--emit-c` of probe p02 (`void (*fn)(void* env, …); void* env;`) | run |
| Named function assigned to an existing function-typed `var` | BYN2019 "`isSmall` is a function, not a value" (the initializer form works) | probe p16 | run |
| Lambda at a script's top level | works | probe p13 prints `true` | run |
| `Panic.handler = f` (a stored named function) | works | `tests/cases/run/on-panic-order.byn` | read (golden exists, not re-run) |
| `dyn I` by value (owned) | **BYN2809** "`dyn IHandler` is not supported yet", help "write `dyn ref IHandler`" | probe p05; `resolveDyn` in `src/semantics/typeresolve.byn:636` | run |
| `dyn ref I` as a struct field | **BYN3001** "a struct field cannot hold a borrowed `dyn ref IHandler`" | probe p06 | run |
| `List<dyn ref I>` as a local, a return, **and as a struct field** | accepted; dispatch works; the region check catches a referent freed first (BYN3002) | probes p08b (prints 2, 11), p18 (prints 8), p17 (field accepted), p17b (BYN3002) | run |
| Interface method `uses` as an upper bound | works (BYN6005 on an implementation that prints) | probe p05 (first try) | run |
| Generic struct holding a handler struct, `Button<H> where H : IClickHandler`, and `List<H>` of them | works, static dispatch, `ref this` handlers mutate their own state | probes p03 (prints `Salam 5`, `6`), p14 (prints `1 11`) | run |
| Union "message" values in a node field and in `Map<i64, Action>`, dispatched by `switch` | works | probe p04 (prints `Salam, Aisha!`, `Salam, Bilal!`, `5 true`) | run |
| Kit generic over the app's message type, `update` passed as a parameter | works | probe p19 (prints `Salam, Aisha!`, `3`) | run |
| `Owned(x)` in user code | works | probe p21 | run |
| `Event<T>` | **BYN2002** unknown type `Event` | probe p11 | run |
| `extern c { … }` | **BYN1001**; FFI is not in 0.4 | probe p12 | run |

Every claim in the table was checked by running code except the `Panic.handler` row (an existing golden read, not re-run). The spec citations in §2 and the implementation notes in §4 (what each option must add) are from reading.

## 4. Options

All examples are Bayān as the option would make it, not code that compiles today unless the option says so.

### Option A — spec as written: store function pointers, add owned `dyn (A -> B)` closures

Two parts that can land separately.

**A1, non-capturing function values anywhere.** BYN2822 is lifted for fields, `List`/`Map` elements, optionals, union payloads, returns and constants when the value captures nothing. A capturing lambda stored there is BYN2825 with a fix to `dyn` and `move`.

**A2, owned closures.** `dyn (A -> B)` is a closure whose captures are moved into an allocation from `context.allocator`.

```csharp
type KeyHandler = dyn (Key -> void uses console)

struct Binding {
    Key key
    KeyHandler handler
}

struct Keymap {
    List<Binding> bindings

    void bind(ref this, Key key, to move KeyHandler handler) uses alloc {
        bindings.append(Binding { key: key, handler: move handler })
    }

    void press(this, Key key) uses console {
        for i in 0..bindings.length {
            bindings[i].handler(key) if bindings[i].key == key
        }
    }
}

void main() {
    var keys = Keymap { bindings: [] }
    let name = "Aisha"
    keys.bind(.save, to: move k => print($"Salam, {name}! Saved."))
    keys.press(.save)
}
```

Midad keeps `Map<i64, ReplyHandler> pending` with `type ReplyHandler = dyn (Json -> void uses console, alloc)` and removes the entry when the reply arrives.

- **Compiler work.** A1: per-position lifting of BYN2822 with a "captures nothing" check, a static region for non-capturing values, function types as generic arguments (`List<Pred>`), BYN2825 live, diag and run cases. A2: parse `dyn (…)`, the closure type, `move` lambdas (retiring the BYN2782 placeholder), a heap environment that records its allocator, `unique` semantics and `dispose`, the conversion of a `dyn` closure to a plain function-typed argument, the debug owner check, emitter layout, laws.
- **Memory.** A1 values are a code pointer with a null environment; nothing to free. A2 closures are `unique` (they own the environment): moved, never copied implicitly, freed once with the allocator they recorded (the `Subscription` rule of §16.1). A captured borrow must be copied first, or the closure is bound to its region by §9.4 rule 8.
- **Effects.** The stored type's `uses` is the bound (§14, already checked for locals); `press` carries the bound's effects; creating a `dyn` closure `uses alloc`.
- **FFI.** A1 values map to C function pointers through a generated thunk without the `env` parameter. An A2 closure fits the C "function plus `void* userdata`" pattern directly; keeping it alive while C holds it is the `unsafe` caller's job.
- **Cost.** A1: about 6–8 tasks. A2: about 15–20 tasks.
- **Forecloses.** Shared closures without an explicit copy (A2 is move-only); a closure that mutates its own captures needs a further rule (the spec has none).

### Option B — owned interface objects: `Owned<dyn I>`

A handler is a struct that conforms to a one-method interface. Its state is its fields, written out. `Owned<dyn I>` stores it; lambdas stay parameter-only.

```csharp
interface IClickHandler {
    void handle(ref this, Click click) uses console
}

struct Greeter : IClickHandler {
    string name
    i64 times

    void handle(ref this, Click click) uses console {
        times += 1
        print($"Salam, {name}! ({times})")
    }
}

struct Node {
    string label
    Owned<dyn IClickHandler> handler
}

void main() {
    var nodes: List<Node> = []
    nodes.append(Node { label: "hello", handler: Owned(Greeter { name: "Bilal", times: 0 }) })
    nodes[0].handler.value.handle(Click { x: 3, y: 4 })
}
```

- **Compiler work.** `dyn I` allowed as the argument of `Owned` only (BYN2809 stays elsewhere), the coercion `Owned<T>` to `Owned<dyn I>` where `T : I` (vtable with a drop entry), calls through `.value`, `ref this` calls on an owned element, diag and run cases. The vtables and dyn-safety checks of `dyn ref I` exist already.
- **Memory.** `Owned(…)` allocates visibly; the owner disposes it once; the conformer's own fields are disposed with it. No hidden environment.
- **Effects.** The interface method's `uses` is the bound (§3.15, §14; checked today, probe p05).
- **FFI.** A C "function plus userdata" API takes the `Owned` pointer as userdata and one exported trampoline per interface method.
- **Cost.** About 8–10 tasks.
- **Forecloses.** Nothing in A: A2 could later be defined as `Owned<dyn>` of a compiler-made struct holding the captures. The price is ceremony: one struct per kind of handler.

### Option C — messages as data, no new language feature

A handler is stored as a value of the app's own `union` (what to do), and one `update` function, passed as a parameter, interprets it. The kit is generic over the message type. This compiles on this branch (probes p04, p19).

```csharp
struct Node<M> {
    string label
    M clicked
}

struct Ui<M> {
    List<Node<M>> nodes
}

union Msg {
    greet(string who)
    add(i64 n)
}

struct Model {
    i64 total
}

Model update(Model m, by Msg msg) uses console {
    switch msg {
        case .greet(let who):
            print($"Salam, {who}!")
            return m
        case .add(let n): return m with { total: m.total + n }
    }
}

Model click<M>(Model m, at i64 index, from Ui<M> ui, by ((Model, M) -> Model uses console) handler) {
    return handler(m, ui.nodes[index].clicked)
}
```

Midad keeps `Map<i64, Pending>` where `union Pending { hover(DocId doc, i64 offset) definition(DocId doc) … }` says what to do with the reply; timers are a `List<Timer<Msg>>` of a deadline and a message.

- **Compiler work.** None required. Helpful, independent of the options: `ref` parameters in function types (so `update` can be `(ref Model, Msg) -> void` instead of returning a model, gap 1 below).
- **Memory.** Plain data; collections allocate as usual; a message holding a borrowed string copies it when stored (§9.4 rule 3).
- **Effects.** `update`'s effects flow to the caller of the run loop through the polymorphic parameter rule (§14); the kit declares no bound.
- **FFI.** Unchanged; a C callback still needs A1 or B.
- **Cost.** 0 compiler tasks; 2–3 tasks for the idiom in `docs/bayan-style.md` and a sample.
- **Forecloses.** Nothing. Its limit is a closed set of messages per program: plug-ins added after the build cannot register handlers.

### Side by side

| | A1 | A2 | B | C |
|---|---|---|---|---|
| Captured state | none | moved-in captures | explicit fields | message payload |
| Handler mutates its own state | no | not specified | yes (`ref this`) | via the model |
| Allocation | none | per closure, `uses alloc` | per handler, `Owned(…)` | none beyond collections |
| C callback | function pointer | fn + userdata | fn + userdata | needs A1 or B |
| Compiles today | no | no | no | yes |
| Rough tasks | 6–8 | 15–20 | 8–10 | 0 (2–3 docs) |

## 5. Recommendation

Use **C now**: Lawh and Midad can be written on this branch, with nothing hidden in the cost. Land **A1 next**: it is the spec as written, small, and it is the shape a C callback needs. Hold the decision between **A2 and B** for state-carrying handlers until Lawh or Midad shows a case C cannot express (plug-ins are the likely one); when it comes, build B first and define A2's `dyn (A -> B)` as sugar over it if the lambda form is still wanted.

## 6. Questions for the owner

1. **How are state-carrying stored handlers written?**
   (a) closures, `dyn (A -> B)` with `move` captures, as §3.16 says (A2);
   (b) handler structs stored as `Owned<dyn I>` (B);
   (c) neither for now: messages as data (C) until a case needs more.
2. **Should function values that capture nothing become storable now (A1)?**
   (a) yes, in every position BYN2822 covers today;
   (b) yes, but only fields, `List`/`Map` elements and union payloads, not return types;
   (c) not yet.
3. **If closures come (A2), can they be copied?**
   (a) never: move-only;
   (b) move-only, with an explicit `.copy(to: alloc)` when every capture can be copied;
   (c) copied implicitly when no capture owns memory (each copy would allocate a new environment, an allocation the source does not show).
4. **How does a stored handler change the app's state?**
   (a) through `ref` parameters in function types, `(ref Model, Msg) -> void`;
   (b) through `ref this` methods of a handler struct (B);
   (c) it doesn't: it returns a new model, or captures stay read-only.
5. **May a stored closure borrow, instead of owning, what it captures?**
   (a) no: it owns its captures (as §16.1 rule 8 says for events);
   (b) yes, and the closure is bound to the borrowed value's region (§9.4 rule 8);
   (c) only static data (literals, `const`) may be captured without a move.
6. **When?**
   (a) in 0.5;
   (b) after concurrency (spec 027), since Midad's LSP client needs child processes and fibers anyway;
   (c) when Lawh or Midad asks for it.

## 7. Spec gaps

1. **`ref` and `move` parameters in function types.** §3.16 lists function-type forms without parameter modifiers; the parser rejects `(ref Model, i64) -> void` (probes p20, p20b). A handler that changes app state needs one, or a rule saying it never does.
2. **`dyn (A -> B)` is one sentence.** Unstated: whether it is `unique`; how it is created (does a `move` lambda convert implicitly, and is the `alloc` visible there?); which allocator frees it; whether it converts to a plain `A -> B` argument; whether its captures are mutable; whether `move` moves every capture or only the named ones.
3. **`dyn I` by value.** §3.15 says `dyn IShape` dispatches "through a fat pointer (no allocation)", but an owned value of unknown size needs storage somewhere; the compiler reports BYN2809. The spec does not say where the value lives or whether `Owned<dyn I>` is the owned form.
4. **`Event<T>.subscribe` takes `by (T -> void) handler`**, a plain function type, while §3.16 says a stored lambda that captures is a `dyn (A -> B)`, and §16.1 rule 8 says the handler owns its captures. The parameter type and the storage rule disagree.
5. **"A parameter the callee stores" (§14)** takes the bound of the place it is stored in, but nothing in a signature marks a parameter as stored (a `move` modifier? the `dyn` type?), so a caller cannot tell from the signature which rule applies.
6. **Equality and hashing of a struct with a function field.** §3.10 derives `==` for structs "whose fields support them"; whether a function value supports `==` (pointer identity?) is not stated.
7. **C callbacks (§18).** No rule for turning a Bayān function value into a C function pointer: `@exportC` covers named functions; the `{fn, env}` representation has an extra `env` parameter; the userdata pattern is not mentioned.
8. **`List<dyn ref I>` in a struct field.** §3.15's self-hosting gaps say there is no `List<dyn ref I>`, yet the compiler accepts one as a local, a return and a struct field (probes p08b, p17, p18) while a single `dyn ref I` field is BYN3001 (probe p06). §9.4 rule 8 covers a struct holding a borrow; it does not say whether a collection of borrows inside a struct counts. Related, probe p17c: `a.k = 5` on a local while a struct's list holds a `dyn ref` to `a` compiles, and the call through the list sees the new value; §9.4 rule 5 forbids only structural changes, but a `dyn ref` is a mutable borrow, and §9.4 rules out two mutable aliases.
9. **The §3.16 heading** says "a lambda outside a function body is not supported", yet a lambda at a script's top level works (probe p13); the heading's scope is unclear.

Found while probing, not a spec gap: assigning a named function to an existing function-typed `var` (`p = isSmall`) is BYN2019, while the initializer `var p: Pred = isBig` is accepted (probe p16); §3.16 "named functions as values" makes no such distinction.
