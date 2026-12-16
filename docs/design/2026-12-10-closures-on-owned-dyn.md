# `dyn (A -> B)` closures as sugar on `Owned<dyn I>`

Snapshot: 2026-12-10; not maintained. Design only; no compiler, runtime or test changes. Brief:
`docs/handoffs/2026-12-10-2130-closures-on-owned-dyn-design.md`. Inputs: `docs/design/2026-12-10-stored-callbacks-options.md`
(*Option A*, *Option B*, *Spec gaps*, *Owner decisions (2026-12-10)*, *Spec text (owner picks, round 2)*); spec §3.15,
§3.16, §9.4, §10, §16.1, §18 and Appendix A; and the callbacks tasks 1–3 implementation as it stands on
`review/callbacks-landing` (6034d1ab5), **not yet on `dev`**: `Owned<dyn I>` (ed539d934, 5693fbf90, c6922f16a), stored
non-capturing function values and `ref`/`out` in function types, `Sender.trySend`, the cases
`run/owned-dyn-handlers`, `run/owned-dyn-debug`, `diag/owned-dyn`, `diag/owned-dyn-value-borrow`,
`run/function-value-stored`, `diag/function-value-stored-captures`, `diag/lambda-modifier-mismatch`,
`diag/lambda-out-unassigned`, and its question entry (Q1329 on that branch, *Callbacks tasks 1–3*).

## Verdict

- A `move` lambda whose expected type is `dyn F` becomes a hidden struct holding its captures, conforming to a hidden
  one-method interface for `F`, boxed by the `Owned<dyn I>` machinery that tasks 1–3 built. No new runtime type, no new
  vtable shape, no closure thunk.
- `dyn F` is a **distinct type** whose representation is `Owned<dyn I_F>`. It is `unique` (owner Q4), records its
  allocator (round 2), takes `ref`/`out` parameters (owner Q3) and never crosses into C (owner Q5).
- **Blocking:** the merged `Owned<dyn I>` releases a box only when a local holds it, and its vtable `drop` releases
  nothing the conformer holds (Q1329 (6)). A closure in a field or a list (the whole point) therefore leaks its box, and
  any closure that captures a `List`, `StrBuf`, copied `string` or another closure leaks those too. Derived cleanup for
  `Owned<dyn I>` (Q1329 (6b)) is task 1 below.

## What the merged code gives (read from `review/callbacks-landing`)

| Piece | What it is | Where |
|---|---|---|
| `Owned<dyn I>` type | `Owned` of an interned `dynRef` with `owned: true`; `dyn I` by value resolves only as `Owned`'s argument (BYN2809 elsewhere) | `src/semantics/types.byn` `internDynOwned`, `isOwnedDyn`; `typeresolve.byn` `resolveDyn(owned:)` |
| Conversion | `Owned<S>` → `Owned<dyn I>` when struct `S` conforms to `I` (`.toOwnedDyn`); not on to `Owned<dyn I>?` (todo LOW) | `src/semantics/conversions.byn:47` |
| Layout | fat pointer `{void* data, const struct byn_ovt_I* vt}`; `byn_ovt_I` = the interface's slot table `m`, then `drop`, then `size` | `src/emitter/cprint/types.byn` `t7Define`, `ownedVtable` |
| Box | `byn_owned_new(&v, size, byn_context)`: a 16-byte header `{from, size}`, then the payload; `byn_owned_release` frees with `from` | `runtime/bayan-rt.c:1495-1520`, `src/emitter/cprint/expr.byn` `.ownedNew` |
| `drop` slot | `bynh_odrop_S(void* self)` is empty: "0.5 has no derived cleanup" | `types.byn` `ownedVtable` |
| Release | only an `Owned<dyn I>` **local**, at block end, via the spec 027 handle drops (`v.vt->drop(v.data); byn_owned_release(v.data)`); never in a field, list element or optional | `src/emitter/cprint/channel.byn` `t86DropCall`, `lowerchannel.byn` |
| Calls | methods, `ref this` included, called on the `Owned<dyn I>` itself, also on a `let` local and a list element; no `.value` (BYN2003) | `run/owned-dyn-handlers`, `diag/owned-dyn-value-borrow` |
| Copy | `unique`: `let b = a` is BYN2780 | `diag/owned-dyn` |
| Fibers | not relocatable: no channel item | Q1329 (7) |
| Function types | carry `ref`/`out` modifiers; C emits a pointer for each; a lambda repeats them (BYN2851 on the branch) | `conversions.byn` `functionTypeModifier`, `express4.byn` `bindLambda` |
| Capturing lambda stored | BYN3223 "`the lambda on line N` captures, so `x` cannot store it" | `src/semantics/region2.byn` `t41StoredLambda` |

Where the design doc's text differs from this code, this doc follows the code: `Owned<dyn I>` has no `.value` (the
design doc's option B shows none either, but Q1329 (7) makes it a rule); release happens only for locals (the design doc
assumed `Owned`'s `dispose`, which 0.5 does not have); the owned vtable is `{m, drop, size}` with the interface table
nested, not flat.

## Lowering

### What `dyn F` is in the type system

`F` is a function type, written in place (`dyn (i64 -> void uses console)`) or through an alias (`dyn Clicked`, design
doc spec gap 3). Three options:

| Option | Meaning | Trade-off |
|---|---|---|
| (a) alias | `dyn F` is spelled-out sugar for `Owned<dyn I_F>`; the two are the same type | Nothing new in the checker past the interface; but `I_F` leaks into messages (`expected Owned<dyn …>`), and a user could write the hidden interface's name |
| (b) **distinct type** | a type kind of its own (`dynFunction`, interned by `F`) whose layout, conversion, call and drop delegate to `Owned<dyn I_F>` | One more type kind; messages say `dyn (i64 -> void)`; a user struct cannot conform to `I_F` by accident |
| (c) user interface | a user struct conforms explicitly (`struct Counter : dyn (i64 -> void)`) and implements `invoke` | Users get two ways to write a handler object; needs interfaces over function types in conformance lists |

**Pick (b).** The hidden interface `I_F` is interned per function type, so two closures of one `F` share one slot
table shape. It has one method, `invoke(ref this, …)` with `F`'s parameters, modifiers, return, `uses` and `fails`. It
cannot be named in source. `Owned<dyn (A -> B)>` is BYN2809's position (`dyn` by value inside `Owned`) and is rejected
with a fix to `dyn (A -> B)` (question 1 asks the owner to confirm the spelling).

### A `move` lambda

For each `move` lambda whose expected type is `dyn F`, the compiler builds:

1. a hidden struct `Closure_<file>_<line>_<col>` with one field per capture, in first-use order, each with the captured
   binding's type (rule *Mutable captures* fixes which are `var`);
2. a conformance of that struct to `I_F`, whose `invoke(ref this, …)` is the lambda body with each capture read as a
   field of `this`;
3. at the lambda's place, `Owned(Closure_… { c1: move? c1, … })` converted by `.toOwnedDyn` to the `dyn F`.

So the box's allocator is `context.allocator` at the lambda (recorded by `byn_owned_new`), its vtable is
`bynh_ovtab_Closure_…_I_F`, and its `drop` is the hidden struct's derived drop (task 1).

### A call `f(x)`

`f(x)` on a place of type `dyn F` binds as `f.invoke(x)`: a `ref this` call on the box, the same path as
`rows[i].handler.click(n)` in `run/owned-dyn-handlers`. Arguments are positional (§3.16); `ref`/`out` arguments repeat
their modifier; a `fails` type needs `try` or `catch` (BYN2602); the call has `F`'s `uses`. Because the call is
`ref this`, it modifies the place's root local for the borrow rules (§9.4 rule 5): `rows[0].clicked(1)` while a borrow
of `rows` is alive is BYN3004, as for any handler object.

### A function value that captures nothing

A named function or a non-capturing lambda where `dyn F` is expected converts implicitly: a hidden field-less struct
whose `invoke` calls the function. It costs one allocation (the 16-byte header), so a `dyn F` field can be filled from a
static handler without a wrapper. A later optimisation may point `data` at a static sentinel, but that needs
`byn_owned_release` to skip it, so it is not part of the design.

### A `dyn F` passed where a plain `F` is expected

`any(xs, by: row.pred)` where `pred` is a `dyn (i64 -> bool)`: the argument converts to a plain function value whose
code is a per-`I_F` trampoline and whose environment is the box. It is a borrow of the place (§3.16 *Lifetime*), so the
existing frame rules keep it from outliving the closure. No allocation.

### Example 1: a click counter (Lawh's node table)

What the user writes:

```csharp
type Clicked = i64 -> void uses console

struct Row {
    string label
    dyn Clicked clicked
}

void main() {
    var rows = List<Row>()
    let name = "Bilal"
    var count = 0
    rows.append(Row {
        label: "count",
        clicked: move n => {
            count += n
            print($"Salam, {name}! {count}")
        },
    })
    rows[0].clicked(1)
    rows[0].clicked(2)
}
```

What it lowers to (hidden names are shown for reading; they cannot be written in source):

```csharp
interface IFn_i64_void_console {
    void invoke(ref this, i64 n) uses console
}

struct Closure_main_9_18 : IFn_i64_void_console {
    string name
    i64 count

    void invoke(ref this, i64 n) {
        count += n
        print($"Salam, {name}! {count}")
    }
}

struct Row {
    string label
    Owned<dyn IFn_i64_void_console> clicked
}

void main() {
    var rows = List<Row>()
    let name = "Bilal"
    var count = 0
    let c1: Owned<dyn IFn_i64_void_console> = Owned(Closure_main_9_18 { name: name, count: move count })
    rows.append(Row { label: "count", clicked: move c1 })
    rows[0].clicked.invoke(1)
    rows[0].clicked.invoke(2)
}
```

It prints `Salam, Bilal! 1` and `Salam, Bilal! 3`. `count` is moved-from after the lambda; reading it is BYN2781.

### Example 2: Midad's injectable clock

What the user writes:

```csharp
type Now = () -> Instant uses clock

struct Buffer {
    List<Edit> edits
    dyn Now now
}

Buffer realBuffer() => Buffer { edits: List<Edit>(), now: () => Instant.now() }

test "edits one second apart do not group" {
    var t = Instant(unixSeconds: 1000)
    var b = Buffer { edits: List<Edit>(), now: move () => {
        t += 1s
        return t
    } }
    b.insert("a", at: 0)
    b.insert("b", at: 1)
    assert b.edits.length == 2
}
```

`() => Instant.now()` captures nothing and converts implicitly; a built-in named as a value is still BYN2824, so it is
a lambda. The fake's `uses` is empty, within the bound. What it lowers to:

```csharp
interface IFn_void_Instant_clock {
    Instant invoke(ref this) uses clock
}

struct Closure_realBuffer_5_51 : IFn_void_Instant_clock {
    Instant invoke(ref this) => Instant.now()
}

struct Closure_test_10_50 : IFn_void_Instant_clock {
    Instant t

    Instant invoke(ref this) {
        t += 1s
        return t
    }
}

Buffer realBuffer() => Buffer { edits: List<Edit>(), now: Owned(Closure_realBuffer_5_51 {}) }
```

and in the test `now: Owned(Closure_test_10_50 { t: move t })`. A method of `Buffer` reads the time as `now()`, which is
`now.invoke()` and needs `ref this` on the buffer. If `Instant` arithmetic is not in the build when this lands, the run
case uses an `i64` millisecond reading instead.

## Rules to settle

### Mutable `move` captures of a `var` (design doc spec gap 4)

| Option | Meaning | Trade-off |
|---|---|---|
| (a) immutable | every capture is a read-only copy (§3.16 today); state needs a handler struct | No new rule; but the counter, the commonest one-off callback, cannot be a closure, which is why closures were wanted |
| (b) **moved `var`** | a `var` captured by a `move` lambda becomes a `var` field, mutable in the body; the outer `var` is moved-from from that point, even for a plain value (BYN2781 on a later read) | Rust's `move` + `FnMut` without the surprise that the outer `var` silently stops tracking; one rule to teach |
| (c) capture list | `move [var count = 0] n => …` declares the state | Clear, but new syntax beside `move` that §3.16 does not have |

**Pick (b).** A `let` capture stays read-only (BYN2104 on an assignment in the body). Because a body may mutate,
`I_F.invoke` is always `ref this`. Consequence: a closure in the callbacks registry is never re-entrant (round 2 rule 13
panics `callback re-entered` on a `ref this` method at depth above 0); a re-entrant handler is a handler struct with a
read-only method. Two closures cannot share one counter; shared state stays in app data or goes through `trySend`.

### Copy

Owner Q4 decided `unique`: `let g = f` is BYN2780 with the `move f` fix, as `diag/owned-dyn` shows for
`Owned<dyn I>`. Options considered there: `.copy()` deep-copying the captures, or a reference-counted environment. No
`.copy()` is added. A `move` lambda moves `unique` captures (a `List`, `StrBuf`, `Owned`, another `dyn F`) in, leaving
them moved-from; a non-`move` lambda capturing one stays BYN2780.

### Allocator

| Option | Meaning |
|---|---|
| (a) **`context.allocator` at the lambda**, recorded in the box header | What `Owned<T>` does (`byn_owned_new`), and §16.1 rule 9 for `Subscription` |
| (b) an explicit `move(to: alloc) n => …` | Precise, but new syntax for a rare need; `provide` already sets the allocator for a block |
| (c) always the general allocator | Simple, but breaks arenas and the `Owned` rule |

**Pick (a).** Freed with the recorded allocator whatever `context.allocator` is at the drop. A closure boxed in an
arena borrows the arena's region (§9.4 rules 3, 6, 8; round 2 rule 19): it cannot outlive the arena, and
`arena.reset()` while one is live is an error (BYN3002, BYN3003, existing). Captures moved in keep their own allocators.

### `ref` and `out` parameters in a closure's type

Owner Q3 applies unchanged: `dyn ((ref App, i64) -> void)` is legal; the lambda repeats the modifier,
`move (ref app, n) => { app.total += n }` (a block body: an assignment is a statement, Q1329 (3)); a missing or extra
modifier is the lambda-modifier diagnostic (BYN2851 on the branch); an `out` parameter must be assigned on every path
(BYN2103, `diag/lambda-out-unassigned`). `invoke` takes the same modifiers; the C slot takes a pointer for each, as
`t7FunctionSignature` already emits. A `ref` parameter of the closure is never a capture.

### Errors (`fails`) in the signature

Bayān has no `throws`; the brief's word maps to `fails`. Options: (a) **allowed**: `dyn (string -> Doc fails
ParseError)`, `invoke` declares `fails ParseError`, and a call needs `try`/`catch` (BYN2602); (b) closures cannot fail
and handle their own errors (§16.1 rule 2's stance for event handlers). **Pick (a)**: it is what a plain function type
already allows, and `Event<T>`'s rule 2 still applies at `subscribe`, which takes a non-failing `dyn F`.

### Capture of borrowed values

| Captured binding | Rule | Diagnostic |
|---|---|---|
| a `string` view or a span (`let s = line[0..4]`) | **the closure borrows the source's region** (§9.4 rule 8: a struct holding a borrow is bound to the referent's region), as `Owned(Counter { name: view })` already is; stored past the region it is BYN3002 with a closure help: copy before the lambda, `let s = s.copy()` | BYN3002 (new help text) |
| a string literal or `const` | static, goes anywhere (§9.4 rule 7) | none |
| a `ref`, `out` or `in` parameter, `this` | not capturable (§3.16) | BYN2821, unchanged |
| a `ref` local or a `dyn ref I` | a borrow that cannot move into a box | BYN2821 with reason "it is a borrow; copy what you need first" |
| a `var` without `move` | unchanged (§3.16) | BYN2821 |

Options considered for the view case: (b) always an error, forcing `.copy()` (simplest to explain, but stricter than
the handler struct it lowers to, so the sugar would reject what its expansion accepts); (c) an implicit copy (hides an
allocation, against §16.1 rule 4's explicit-cost stance). `Event<T>.subscribe` keeps BYN2825 for a borrowing handler
(§16.1 rule 8), because an event outlives its subscribers' frames.

### `suspend` closures and fibers

**Pick:** `dyn (() -> void uses suspend)` is legal; `invoke` is `uses suspend`, and a call is a suspend point under the
ordinary rules. A `dyn F` is not relocatable (Q1329 (7)), so no channel carries one (BYN3221) and none crosses workers.
A child fiber may call a parent's closure through the existing borrow rule (§9.4 rule 8, BYN3220). A closure whose `F`
has `suspend` cannot be reserved for C (round 2 rule 1). Options considered: forbidding `suspend` in `dyn F` (loses the
LSP reply handler that awaits more I/O), or making closures relocatable (needs the same for `Owned<dyn I>` first).

### Equality and `Debug` output

- **Equality.** No `==` or `!=` on `dyn F` (BYN2208). A handler is found again through its key (a `Map` key, a
  `Registration`, a `Subscription`), never by comparing code. Considered: identity (box address), which is useless on a
  `unique` value since no two live values share a box.
- **Debug.** `$"{f, as: .debug}"` and `dbg(f)` print the type and the lambda's place, `dyn (i64 -> void uses
  console) at main.byn:9:18`, and no captures (a capture may be a `Secret`; output stays stable when captures change).
  Like `Uptime(81234567 ns)`, it does not round-trip; a struct holding one prints that field this way. Considered:
  printing the captures as a struct literal (exposes hidden names), or refusing debug output (then a `Row` with a
  handler could not be printed). What `Owned<dyn I>` prints today was not checked; the closure form should match it.

## Diagnostics

Codes are assigned at implementation. Hint: the next free 28xx on `dev` is BYN2853, but the branch's BYN2851
(`lambdaModifierMismatch`) collides with `dev`'s BYN2851 (`pairwiseParameter`), so the landing renumbers first.

| Code | Name | Message | Help |
|---|---|---|---|
| BYN???? | closureNeedsMove | the lambda captures `{0}`, so it must be written `move` to become `{1}` | write `move` before the lambda |
| BYN???? | moveLambdaNotDyn | a `move` lambda needs a `dyn` function type, and `{0}` is a plain function type | declare `dyn {0}`, or drop `move` if it captures nothing (replaces BYN2782 "cannot move out of a fresh value" for this case) |
| BYN???? | dynNotFunction | `dyn {0}` needs a function type or an interface | write `dyn ({0} -> …)` or name an interface |
| BYN???? | ownedDynFunction | `Owned<dyn {0}>` is written `dyn {0}` | fix: `dyn {0}` (only if question 1 picks (a)) |
| BYN???? | closureCaptureAssigned | `{0}` is captured from a `let`, so the lambda cannot assign it | declare `{0}` with `var` |

Reused, with closure-specific labels where noted: BYN2780 (copying a `dyn F`), BYN2781 (reading a `var` moved into a
closure; label "moved into the lambda on line N"), BYN2821 (capturing a borrow, a `ref` parameter or `this`), BYN2202
(a lambda of another type), BYN2208 (`==`), BYN2602 (an unhandled `fails` call), BYN3002/BYN3003 (a closure outliving
its arena or a borrowed capture's source; help "copy `s` before the lambda"), BYN3004 (calling while the root is
borrowed), BYN3221 (channel item), BYN6005 (a body over the `uses` bound), the lambda-modifier code and BYN2103.
BYN3223's help changes from "keep the state in data" to "write `move` and give the field a `dyn` type" once closures
exist.

## Tests

`run/`:
- `closure-counter`: example 1; two clicks print 1 and 3.
- `closure-clock`: example 2 with the fake; the real one only type-checks.
- `closure-in-list`: closures of one `dyn F` with different captures in a `List`, a `Map` value and an optional field.
- `closure-from-function`: a named function and a non-capturing lambda converted to `dyn F`.
- `closure-to-plain-param`: a `dyn F` passed to a `by (A -> B)` parameter.
- `closure-ref-param`: `dyn ((ref App, i64) -> void)` with a `ref` lambda parameter.
- `closure-fails`: a `fails` closure called with `try` and `catch`.
- `closure-suspend`: a `uses suspend` closure called from a fiber.
- `closure-moves-unique`: captures a `List` and another `dyn F`; both dropped once (debug checker).
- `closure-arena`: boxed in an arena, dropped under another allocator, freed with the arena's.
- `closure-debug` (`// mode: debug`): moves, reassignment and drops under the ownership checker; debug output line.

`diag/`:
- `closure-needs-move`, `closure-move-plain-type`, `closure-copied` (BYN2780), `closure-var-after-move` (BYN2781),
  `closure-let-assigned`, `closure-captures-ref` (BYN2821), `closure-view-outlives` (BYN3002 with the new help),
  `closure-outlives-arena`, `closure-equality` (BYN2208), `closure-channel-item` (BYN3221),
  `closure-effect-over-bound` (BYN6005), `closure-modifier-mismatch`, `closure-dyn-not-function`,
  `closure-owned-spelling` (if question 1 picks (a)).

Leak bound: `bounds/closure-no-leak` in `src/driver/bounds.byn` beside `owned-dyn-no-leak`: 5,000,000 closures that
capture a `List<i64>` and a copied `string`, made, stored in a list row, called and dropped, under 16 MB. Break test: an
empty hidden-struct drop makes it fail.

## Tasks (build order)

1. **Derived cleanup for `Owned<dyn I>`** (Q1329 (6b), prerequisite): the vtable `drop` runs the conformer's field
   drops; an `Owned<dyn I>` in a field, list element, map value or optional is released with its owner; `Owned<S>`
   converts to `Owned<dyn I>?`. Files: `src/emitter/cprint/types.byn` (`ownedVtable`), `src/emitter/lowerchannel.byn`.
   Done when a `bounds/owned-dyn-field-no-leak` with a conformer holding a `List` passes under LSan.
2. **Parse `dyn` before a function type and an alias.** `src/parser/types.byn` and its test. Done when
   `dyn (i64 -> void)` and `dyn Clicked` dump as `dynType` with a function inner.
3. **The `dyn F` type** (distinct kind, hidden `I_F` interned per function type, `dynNotFunction`, `Owned<dyn F>`
   rule). `src/semantics/types.byn`, `src/semantics/typeresolve.byn`. Done when `diag/closure-dyn-not-function` and a
   field of `dyn F` type-check.
4. **`move` capture analysis**: `var` captures mutable and moved-from, `unique` captures moved, borrows rejected or
   region-bound, `closureNeedsMove`, `moveLambdaNotDyn`, `closureCaptureAssigned`. `src/semantics/express4.byn`
   (`bindLambda`, `capture`). Done when the `diag/closure-*` capture cases pass.
5. **Lowering**: the hidden struct, its conformance and `invoke`, the `Owned(…)` and `.toOwnedDyn` at the lambda. A new
   `src/semantics/closure.byn`. Done when `run/closure-counter` and `run/closure-moves-unique` pass.
6. **Calls and conversions**: `f(x)` as `invoke`, function value to `dyn F`, `dyn F` to a plain `F` argument.
   `src/semantics/conversions.byn`, `src/semantics/calls4.byn`. Done when `run/closure-from-function` and
   `run/closure-to-plain-param` pass.
7. **Regions**: borrowed captures bind the closure, arena region, the BYN3002 help and BYN3223's new help.
   `src/semantics/region2.byn`. Done when `diag/closure-view-outlives` and `diag/closure-outlives-arena` pass.
8. **Debug output and the remaining `run/` cases** (`fails`, `suspend`, arena). `src/emitter/cprint/` format helper.
   Done when `run/closure-debug` passes.
9. **Leak bound, diagnostic pages, spec text** for §3.16 (replacing "not in 0.5: `move () => …`, `dyn (A -> B)`").
   Done when `bounds/closure-no-leak` and its break test pass and each new code has a `docs/diagnostics/` page.

## Questions for the owner

1. **How is the type spelled?**
   (a) `dyn (A -> B)`, as §3.16 and option A wrote it: `dyn Clicked clicked`. `Owned<dyn (A -> B)>` is an error with a
   fix.
   (b) `Owned<dyn (A -> B)>`, like `Owned<dyn IClick>`: one rule for every owned dynamic value, longer fields.
   Pick: (a). A closure is always owned, so `Owned` says nothing; the spec text already uses (a).
2. **Build derived cleanup first, or ship closures without it?**
   (a) Task 1 first: closures land only when a box in a list row and its captured `List` are freed.
   (b) Ship closures now, restricted to captures of plain values and literals (BYN???? on a `List`, `StrBuf`, copied
   `string` or `dyn F` capture), and lift the restriction with task 1. A closure in a row still leaks its 16-byte header
   plus captures until then, as `Owned<dyn I>` in a row does today.
   Pick: (a). (b) ships a leak the leak bound would have to exempt.
3. **Does a `move` of a plain `var` consume it?** Rule *Mutable captures* picks yes: after
   `move n => { count += n }`, reading `count` is BYN2781. The other choice keeps the outer `count` readable, frozen at
   the value it had when the lambda was made, which reads like a shared counter but is not.
   Pick: consume it.

## Not in this design

`Event<T>` on `dyn F` (§16.1; separate task once closures exist), closures crossing into C (owner Q5), relocatable
closures and closures on other workers, `.copy()` of a closure, re-entrant closures (`invoke` with a read-only `this`).
