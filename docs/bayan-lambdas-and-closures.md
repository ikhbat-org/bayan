# Lambdas and closures in Bayān, compared with C# and other languages

Snapshot: 2026-12-17 (dev after 0.5.6); not maintained. Sources: `docs/bayan-spec.md` §3.16, the closures design
`docs/design/2026-12-10-closures-on-owned-dyn.md` (on the `worker/lead-zmz6` branch until it lands), the cases under
`tests/cases/run/lambda-*`, `function-value-*`, `owned-dyn-*`, and `docs/bayan-not-planned.md`. Where this page and the
spec differ, the spec wins.

## Words

- **Lambda**: an anonymous function written inline, `x => x * 2`. Same word and same arrow as C#.
- **Closure**: a lambda that **captures** variables from around it and is **stored** to run later (in a field, a list,
  or returned). In C# every lambda can be both; in Bayān they are two tiers:

| Tier | Bayān | Cost | C# equivalent |
|---|---|---|---|
| 1. Passed lambda | `xs.where(x => x > limit)` | zero allocation, inlined; captures are copies | `xs.Where(x => x > limit)` |
| 2. Stored function value, no captures | `Step step = n => n * 2` in a struct field or list | a plain function pointer | `static n => n * 2` stored in a `Func<long,long>` |
| 3. Stored closure with captures | `dyn Clicked clicked = move n => { count += n }` | one heap box, freed by its owner | any capturing lambda stored in a `Func<>`/`Action<>` field |

Tiers 1 and 2 ship today. Tier 3 (`dyn (A -> B)` plus `move`) is being built: tasks 2–4 of 9 are done on
`worker/lead-zmz6`; it is planned for 0.5.7.

## The shape, side by side

### 1. Filter with a captured limit (works today)

```csharp
// Bayān
bool anyAbove(ReadOnlySpan<i64> xs, i64 limit) => xs.any(x => x > limit)
let bigOnes = orders.where(it.total > 100)        // `it` = the one parameter
```

```csharp
// C#
bool AnyAbove(ReadOnlySpan<long> xs, long limit) => xs.ToArray().Any(x => x > limit);
var bigOnes = orders.Where(o => o.Total > 100).ToList();
```

Differences: Bayān has `it` for one-parameter lambdas; parameter types always come from the expected type (no
`(long x) => …`); the call is inlined and allocates nothing. `where`, `first`, `any`, `count`, `sort(by:)` on `List`
are landing on dev this week.

### 2. A function type and a callback parameter (works today)

```csharp
// Bayān
type Pred = i64 -> bool

i64 countWhere(ReadOnlySpan<i64> xs, by Pred p) {
    var n = 0
    for x in xs {
        if p(x) { n += 1 }
    }
    return n
}

bool isEven(i64 x) => x % 2 == 0
print(countWhere(xs, by: isEven))          // a named function as a value
print(countWhere(xs, by: it > 10))
```

```csharp
// C#
delegate bool Pred(long x);                // or Func<long, bool>
long CountWhere(ReadOnlySpan<long> xs, Pred p) { ... }
Console.WriteLine(CountWhere(xs, IsEven));
Console.WriteLine(CountWhere(xs, x => x > 10));
```

Bayān has one function-type syntax `A -> B` instead of `Func`/`Action`/`delegate` (`delegate` is a teaching error
with a fix). Effects and errors are part of the type: `() -> Doc uses net fails ParseError`.

### 3. A table of handlers that capture nothing (works today)

```csharp
// Bayān
type Step = i64 -> i64
struct Row { string label; Step step }

var rows = List<Row>()
rows.append(Row { label: "twice",  step: n => n * 2 })
rows.append(Row { label: "square", step: n => n * n })
for row in rows { print($"{row.label}: {row.step(5)}") }
```

```csharp
// C#
record Row(string Label, Func<long, long> Step);
var rows = new List<Row> { new("twice", n => n * 2), new("square", n => n * n) };
foreach (var row in rows) Console.WriteLine($"{row.Label}: {row.Step(5)}");
```

Same shape. In Bayān a stored lambda must capture nothing (BYN3223 says so, with a hint) until tier 3 lands.

### 4. A button with a click counter: a stored closure with state (tier 3, being built)

```csharp
// Bayān (0.5.7)
type Clicked = i64 -> void uses console
struct Button { string label; dyn Clicked clicked }

let name = "Bilal"
var count = 0
let ok = Button {
    label: "OK",
    clicked: move n => {
        count += n
        print($"Salam, {name}! {count}")
    },
}
ok.clicked(1)        // Salam, Bilal! 1
ok.clicked(2)        // Salam, Bilal! 3
// print(count)      // BYN2781: `count` was moved into the lambda
```

```csharp
// C#
var name = "Bilal";
var count = 0;
var ok = new Button("OK", n => { count += n; Console.WriteLine($"Salam, {name}! {count}"); });
ok.Clicked(1);
ok.Clicked(2);
Console.WriteLine(count);   // 3: C# shares `count` with the lambda
```

The key difference: C# **shares** the captured variable with the outer scope (the lambda and the method see one
`count`). Bayān **moves** it into the closure (`move` is required); afterwards the outer `count` is gone, so there is
never a hidden second writer. This is Rust's `move` closure model, not C#'s.

### 5. Today's workaround for tier 3: a handler object (works today)

```csharp
// Bayān
interface IClick { void click(ref this, i64 n) }
struct Counter : IClick {
    string name
    i64 count
    void click(ref this, i64 n) { count += n; print($"Salam, {name}! {count}") }
}
struct Button { string label; Owned<dyn IClick> handler }
let ok = Button { label: "OK", handler: Owned(Counter { name: "Bilal", count: 0 }) }
```

This is exactly what a `move` lambda lowers to: the compiler writes the hidden struct for you.

### 6. A fake clock for tests (tier 3)

```csharp
// Bayān (0.5.7)
type Now = () -> Instant uses clock
struct Buffer { List<Edit> edits; dyn Now now }

Buffer realBuffer() => Buffer { edits: List<Edit>(), now: () => Instant.now() }

test "edits one second apart do not group" {
    var t = Instant(unixSeconds: 1000)
    var b = Buffer { edits: List<Edit>(), now: move () => { t += 1s; return t } }
    ...
}
```

```csharp
// C#
Buffer RealBuffer() => new(new(), () => DateTime.UtcNow);
var t = new DateTime(...);
var b = new Buffer(new(), () => t = t.AddSeconds(1));
```

## What Bayān has today

| Feature | Bayān | Notes |
|---|---|---|
| Lambda forms | `x => …`, `(a, b) => …`, `() => …`, block bodies | same arrows as C# |
| One-parameter shorthand | `it` (`where(it.isActive)`) | like Kotlin's `it`; C# has none |
| Parameter types | inferred from the expected function type only | a typed parameter is BYN1001 |
| Function types | `A -> B`, `(A, B) -> C`, `() -> void`, with `uses` and `fails` | replaces `Func`/`Action`/`delegate` |
| Type aliases | `type Pred = i64 -> bool` | not generic yet |
| Named functions as values | module-level, non-generic functions | methods, built-ins, generics: wrap in a lambda (BYN2824) |
| Generic functions taking lambdas | `T twice<T>(T x, by (T -> T) step)` | monomorphized |
| Captures | by copy, at creation (law L014) | no shared mutable capture |
| Cost when passed | inlined, zero allocation | C# allocates a closure object for captures |
| Errors | `() -> T fails E`; call with `try`/`catch` | C# has unchecked exceptions |
| Effects | a lambda's `uses` flow to the caller; no `mapAsync`/`tryMap` twins | no C# equivalent |
| `ref` and `out` parameters in function types | `(ref App, i64) -> void` | C# needs a custom delegate |
| Stored function values without captures | fields, lists, maps, arrays | tier 2 |
| Handler objects | `Owned<dyn I>` in fields, lists, maps, optionals | the tier 3 workaround |
| C callbacks | stateless function pointers plus keys with state (spec §18.1) | like C# `[UnmanagedCallersOnly]` + `GCHandle` |
| Lambdas in generators | allowed, with no `yield` inside (BYN rule) | same restriction as C# |

## Being built (0.5.7)

| Feature | State |
|---|---|
| `dyn (A -> B)` stored closures | tasks 2–4 of 9 done (parse, type, capture rules); lowering, calls, regions, leak bound left |
| `move` lambdas, mutable captured `var` (moved in) | capture checks built; moved-from tracking in progress |
| A function value converted to `dyn F` | task 6 |
| `dyn F` passed where a plain `F` is expected | task 6 |
| Closures that `fails`, `uses suspend` (await I/O inside) | task 8 |
| Closures freed with their owner (list row, field, map value) | task 1 done; leak bound in task 9 |
| `List.where/first/any/count/sort(by:)` | landing on dev now |

## Planned later (spec says "not in 0.5", no release fixed)

| Feature | C# equivalent |
|---|---|
| Generic aliases `type Predicate<T> = T -> bool` | `Func<T, bool>` / `Predicate<T>` |
| More collection methods: `select`, `sumBy`, … (§16) | LINQ `Select`, `Sum` |
| `Event<T>` subscriptions holding `dyn F` (§16.1) | `event` + `+=` |
| Capturing a `var` by reference in a passed lambda, under the borrow rules | C#'s default shared capture |
| Effect variables (a function generic over its callback's effects) | none |
| Lambdas in `const` initializers and static data | static readonly delegates |

## Not planned (settled, or outside the design)

| Feature | Why | C# has it? |
|---|---|---|
| `delegate` keyword and multicast delegates | one function-type syntax; `Event<T>` replaces multicast (Appendix A) | yes |
| Shared mutable capture (two closures, one counter) | a closure owns its state; shared state lives in app data or a channel | yes, the default |
| Typed lambda parameters `(int x) => …` | types come from the context only | yes |
| `@` as lambda shorthand; `.member` as a lambda | `it` is the one shorthand; `.member` means a member of the expected type | n/a |
| `==` on closures | find a handler by its key, not by comparing code (BYN2208) | yes (reference equality) |
| Closures crossing into C | owner decision Q5; C gets stateless pointers plus keys | via `GCHandle` |
| Copying a closure (`.copy()`) | closures are `unique`; move them | delegates are shared references |
| Re-entrant closures, closures moved across workers or sent on channels | not in the design; use a handler struct or a message | yes |
| A closure-based row API (`rows.each { }`) | loses `break`, `continue` and outer `return` | n/a |
| Capturing `this` | copy the fields you need into `let` values first (BYN2821) | yes |

No record either way (not decided): expression trees (`Expression<Func<…>>`), local named functions inside functions,
discard parameters `(_, b) => …`.

## Parity with other languages

✅ yes · 🔶 partial or by another route · ❌ no · 🔜 being built for 0.5.7

| Feature | Bayān | C# | Rust | Swift | Kotlin | Go | Java | TypeScript | C++ |
|---|---|---|---|---|---|---|---|---|---|
| Inline lambda | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| One-parameter shorthand | ✅ `it` | ❌ | ❌ | ✅ `$0` | ✅ `it` | ❌ | ❌ | ❌ | ❌ |
| Zero-cost passed lambda | ✅ | ❌ | ✅ | 🔶 | ✅ `inline` | ❌ | ❌ | ❌ | ✅ |
| Capture by copy | ✅ default | ❌ | ✅ `move` | 🔶 capture list | ❌ | ❌ | ✅ effectively-final | ❌ | ✅ `[=]` |
| Capture by shared reference | ❌ | ✅ default | 🔶 borrow | ✅ default | ✅ | ✅ | ❌ | ✅ | ✅ `[&]` |
| Stored closure with state | 🔜 `dyn F` | ✅ | ✅ `Box<dyn Fn>` | ✅ `@escaping` | ✅ | ✅ | ✅ | ✅ | ✅ `std::function` |
| Ownership of captures checked | ✅ / 🔜 | ❌ | ✅ | 🔶 | ❌ | ❌ | ❌ | ❌ | ❌ (dangling `[&]` possible) |
| Errors in the function type | ✅ `fails` | ❌ | ✅ `Result` | ✅ `throws` | ❌ | 🔶 `error` return | 🔶 checked, not in `Function` | ❌ | ❌ |
| Effects in the function type | ✅ `uses` | ❌ | ❌ | 🔶 `async` | 🔶 `suspend` | ❌ | ❌ | ❌ | ❌ |
| Async lambda | 🔜 `uses suspend` | ✅ | ✅ | ✅ | ✅ | ✅ goroutine | 🔶 | ✅ | 🔶 |
| Generic lambda / generic function type alias | 🔶 generic functions; aliases later | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| Methods as values | 🔶 wrap in a lambda | ✅ method groups | ✅ | ✅ | ✅ `::` | ✅ | ✅ `::` | ✅ | ✅ |
| Multicast / events | 🔶 `Event<T>` | ✅ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| Closure equality | ❌ by design | ✅ | ❌ | ❌ | ✅ | ❌ | ✅ | ✅ | ❌ |

## In one paragraph

Bayān's lambdas look like C#'s (`x => …`) but behave like Rust's: captures are copies, a closure that keeps state
owns it (`move`), and a passed lambda costs nothing. Today you get the cheap tiers: lambdas passed to functions and
stored function values that capture nothing, plus handler objects for state. The stored, stateful closure, which C#
gives by default, is the 0.5.7 piece in progress. What Bayān gives up on purpose is C#'s shared mutable capture and
delegate machinery; what it adds is checked ownership, `fails` and `uses` in the type, and `it`.
