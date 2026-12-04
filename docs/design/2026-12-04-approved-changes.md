# Approved changes of 2026-12-04: before and after

Snapshot: 2026-12-04; not maintained. Current text: `docs/bayan-spec.md`

Status: reference, as of 2026-12-04. Not spec; see revision 0028.

For the owner's review. Each section is one approved id of this branch (revision 0028). **Before** is a program and the real output of the dev compiler (`bayan-stage1 run`) on it. **After** is the program as the spec now reads and the output the spec gives; the compiler is not changed yet, so every After is "per spec, compiler not changed yet". Programs are in `tmp/approvals/<id>/main.byn` (not committed).

## L3: `if let` leaves the deferred list
Before: Appendix B lists `if let` as deferred. After: Appendix B no longer lists it, with the note "`if let` left this list: approved 2026-11-15."

```
string? findGuest(string seat) {
    return "Aisha" if seat == "A1"
    return null
}

void main() {
    if let name = findGuest("A1") {
        print($"Salam, {name}")
    } else {
        print("seat is free")
    }
    if let name = findGuest("B2") {
        print($"Salam, {name}")
    } else {
        print("seat is free")
    }
}
```
Before (today's compiler): BYN1002 "expected an expression, found keyword `let`" at each `if let`, and BYN1001 at each `else`. After (if-let branch, plan 028 W2): prints `Salam, Aisha` then `seat is free`; inside the block `name` is `string`, not `string?`.

## L4: a required parameter after the object takes a particle or its own name

**Before**
```
struct Ledger {
    i64 total

    void record(ref this, i64 amount, i64 fee) {
        total += amount - fee
    }
}

void main() {
    var l = Ledger { total: 0 }
    l.record(7, fee: 2)
    print($"{l.total}")
}
```
Output:
```
error BYN5004: `record` has 2 unlabeled parameters; give each but one a particle
  --> tmp/approvals/ask/l4/main.byn:4:10

  4 │     void record(ref this, i64 amount, i64 fee) {
    │          ^^^^^^ 2 unlabeled parameters
    │
  help: keep one unlabeled parameter, the object

error BYN5006: `fee` is a required parameter besides the object and needs a particle
  --> tmp/approvals/ask/l4/main.byn:4:43

  4 │     void record(ref this, i64 amount, i64 fee) {
    │                                           ^^^ needs a particle
    │
  help: label it with `from`, `to`, `until`, `through`, `at`, `by`, `for` or `as`

✗ build failed: 2 errors, 0 warnings
  explain: bayan explain BYN5004
```

**After** (per spec, compiler not changed yet): the same program builds; `fee` has no particle that fits, so its label is its own name, and the call `l.record(7, fee: 2)` prints `5`.

The label is a particle when one fits the parameter's role, otherwise the parameter's own name, fixed at the declaration; BYN5006 no longer reports a missing particle (Q1312).

## L5a: `const` in the §11 table

**Before**
```
const i32 N = 3

void main() {
    print($"{N}")
}
```
Output:
```
error BYN1043: `i32 N` is an input form; write `const N: i32`
  --> tmp/approvals/L5a/main.byn:1:7

  1 │ const i32 N = 3
    │       ^^^^^ type before name
    │
  help: write `const N: i32`; local bindings put the name first
    │ 1 │ const N: i32 = 3
    │   │       ++++++

✗ build failed: 1 error, 0 warnings
  explain: bayan explain BYN1043
```

**After** (per spec, compiler not changed yet)
```
const i32 N = 3

void main() {
    print($"{N}")
}
```
Output:
```
3
```

The §11 table wrote `const N: i32`; it now writes `const i32 N`, type first like every other declaration.

## L5b: module-scope `private`

**Before**
```
private i64 iftarCount() { return 3 }

void main() {
    print($"{iftarCount()}")
}
```
Output:
```
3
```

**After** (per spec, compiler not changed yet)
```
private i64 iftarCount() { return 3 }

void main() {
    print($"{iftarCount()}")
}

// in a second file of the module:
let n = iftarCount()
```
Output:
```
main.byn: ok
other.byn: error: `iftarCount` is private to main.byn   // message text not fixed by the spec
```

§4.1 did not say what `private` means at module scope; it now calls it "file-private", so another file of the module cannot use `iftarCount`.

## L5c: your module wins over `core`

**Before**
```
struct Symbol {
    i64 id
}

void main() {
    let s = Symbol { id: 1 }
    print($"{s.id}")
}
```
Output:
```
error BYN2114: `Symbol` is not a struct
  --> tmp/approvals/L5c/main.byn:6:13

  6 │     let s = Symbol { id: 1 }
    │             ^^^^^^^^^^^^^^^^

✗ build failed: 1 error, 0 warnings
  explain: bayan explain BYN2114
```

**After** (per spec, compiler not changed yet)
```
struct Symbol {
    i64 id
}

void main() {
    let s = Symbol { id: 1 }
    print($"{s.id}")
}
```
Output:
```
warning BYN2834: `Symbol` has the name of a `core` type; this module's `Symbol` is used here
1
```

A `Symbol` declared in your module is used inside it, with the warning BYN2834 at the declaration; string literals still make `core.Symbol`, and diagnostics print `core.Symbol`.

## L5d: `void cancel(this)`

**Before**
```
struct Task {
    i64 id

    void cancel(this) {
        print("cancelled")
    }
}

void main() {
    let t = Task { id: 1 }
    t.cancel()
}
```
Output:
```
error BYN1061: `this` without a state is the default receiver
  --> tmp/approvals/L5d/main.byn:4:17

  4 │     void cancel(this) {
    │                 ^^^^ the default receiver
    │
  help: remove `this`, or add a state: `this is .s`
    │ 4 │     void cancel(this) {
    │   │                 ----

✗ build failed: 1 error, 0 warnings
  explain: bayan explain BYN1061
```

**After** (per spec, compiler not changed yet)
```
struct Task {
    i64 id

    void cancel() {
        print("cancelled")
    }
}

void main() {
    let t = Task { id: 1 }
    t.cancel()
}
```
Output:
```
cancelled
```

The 027 plan wrote `void cancel(this)` and `Sender<T> share(this)`; a bare `this` is never written, so they are `cancel()` and `share()`. The spec itself never had the example.

## L5e: the §1 line about the old language
**Before**
```
§1: A zero-allocation subset of C# is valid Bayan.
```
Not a program, so no compiler output.

**After** (per spec, compiler not changed yet)
```
§1: (line deleted)
```
Not a program, so no compiler output. Bayān is described by its own rules only.


## L6: lambda parameters are names only

**Before**
```
void main() {
    let f = (i64 x) => x + 1
    print(f(1))
}
```
Output:
```
error BYN1001: expected a lambda parameter name, found `i64 x`
  --> tmp/approvals/L6/main.byn:2:14

  2 │     let f = (i64 x) => x + 1
    │              ^^^^^ not a bare name
    │
  help: write the parameter's name only; a lambda takes its parameter types from the function type
        it is passed to

✗ build failed: 1 error, 0 warnings
  explain: bayan explain BYN1001
```

**After** (per spec, compiler not changed yet)
```
void main() {
    let f = (i64 x) => x + 1
    print(f(1))
}
```
Output:
```
error BYN1001: expected a lambda parameter name, found `i64 x`   // unchanged
```

§3.16 no longer allows "typed or not", so §3.16 and §7 agree: a lambda parameter is a name, and a typed one is BYN1001.

## L7: float to integer traps

**Before**
```
void main() {
    let f = 3000000000.0
    let n = i32(f)
    print($"{n}")
}
```
Output:
```
2147483647
```

**After** (per spec, compiler not changed yet)
```
void main() {
    let f = 3000000000.0
    let n = i32.saturatingFrom(f)
    print($"{n}")
}
```
Output:
```
2147483647

// with `i32(f)` in place of `i32.saturatingFrom(f)`: the program traps, exit code non-zero
```

`i32(f)` traps when `f` is `nan` or out of range, in every build mode; `i32.saturatingFrom(f)` saturates and maps `nan` to `0`.

## L8: `try` is a prefix operator over its postfix chain

**Before**
```
i64 count(string s) fails ParseError {
    return try i64.parse(s)
}

void main() fails ParseError {
    assert try count("42") == 42
    let total = try count("1") + try count("2")
    print($"{total}")
}
```
Output:
```
error BYN1054: `try` covers `count("42") == 42`, which cannot fail
  --> tmp/approvals/L8/main.byn:6:16

  6 │     assert try count("42") == 42
    │                ^^^^^^^^^^^^^^^^^ cannot fail
    │
  help: wrap the part that fails in parentheses: `(try count("42"))`
    │ 6 │     assert (try count("42")) == 42
    │   │            ++++++++++++++++

error BYN1054: `try` covers `count("1") + try count("2")`, which cannot fail
  --> tmp/approvals/L8/main.byn:7:21

  7 │     let total = try count("1") + try count("2")
    │                     ^^^^^^^^^^^^^^^^^^^^^^^^^^^ cannot fail
    │
  help: wrap the part that fails in parentheses: `(try count("1"))`
    │ 7 │     let total = (try count("1")) + try count("2")
    │   │                 +++++++++++++++

✗ build failed: 2 errors, 0 warnings
  explain: bayan explain BYN1054
```

**After** (per spec, compiler not changed yet)
```
i64 count(string s) fails ParseError {
    return try i64.parse(s)
}

void main() fails ParseError {
    assert try count("42") == 42
    let total = try count("1") + try count("2")
    print($"{total}")
}
```
Output:
```
3
```

`try` covers the call chain after it, so each failing operand of `+` carries its own `try`; BYN1054 is now only `try` on an operand that cannot fail (`try (a() + b())`, `try !f()` with the fix `!try f()`).

## L9: English naming rules are public-API lints

**Before**
```
struct Queue {
    List<i64> items

    void sorted(ref this) {
        items.append(0)
    }
}

void main() {
    var q = Queue { items: [] }
    q.sorted()
    print("ok")
}
```
Output:
```
error BYN5001: `sorted` changes `this`; name it `sort`
  --> tmp/approvals/ask/l9/main.byn:4:10

  4 │     void sorted(ref this) {
    │          ^^^^^^
    │
  help: name the member that changes `this` with the plain verb, and keep `-ed` for the copy or view

✗ build failed: 1 error, 0 warnings
  explain: bayan explain BYN5001
```

**After** (per spec, compiler not changed yet): the same program builds and prints `ok`, because `sorted` is not public package API. A `public` member of a library package named this way gets BYN5001 as a lint warning instead of an error (Q1319).

Why it was an error before: round 3 (O15) listed BYN5001 among the pattern rules that derived forms depend on, so they hold everywhere (§9 rationale); an `-ed` name was a promise that the member leaves `this` unchanged. The rule judges English words, so it moves to a style lint on public API.

## L11: shadow warning and namespace structs

**Before** (1)
```
struct Json {
    static i64 one() { return 1 }
}

void main() {
    let j = Json {}
    print("built")
}
```
Output:
```
built
warning BYN5014: `one` is not a known verb, noun or adjective
  --> tmp/approvals/L11/main.byn:2:16

  2 │     static i64 one() { return 1 }
    │                ^^^
    │
  help: add it to `grammar` in package.byn: `nouns: ["one"]`, `verbs: ["one"]` or
        `adjectives: ["one"]`
```

**Before** (2)
```
import std.regex

struct Regex {
    i64 id
}

void main() {
    let r = Regex { id: 1 }
    print($"{r.id}")
}
```
Output:
```
1
```

**After** (per spec, compiler not changed yet)
```
struct Json {
    static i64 one() { return 1 }
}

void main() {
    let j = Json {}
}

// and, with `import std.regex` and a same-module `struct Regex`:
```
Output:
```
error BYN2836: `Json` has only static members and is never constructed
warning BYN2835: `Regex` hides `regex.Regex` (from `import std.regex`)
```

A namespace struct (only static members) is never constructed, so `Json {}` and `Json()` are BYN2836; a same-module type with the name of a bare imported type draws the warning BYN2835 and `regex.Regex` still reaches the import. `as` against unit suffixes is held.

## L13: prose translation is post-1.0
Before: §22 had no timing and the roadmap had no row. After: §22 is "(post-1.0)", the roadmap has row 11 and the milestones line says the same.

## L14: BYN7011 explain page
Before: one example (`charge`). After: a second example, `payAndLog(ref Order.placed o)` against `Order.paid payAndLog(move Order.placed o)`.

## L20: `provide alloc:` is the one form

**Before**
```
void main() {
    let arena = Arena()
    provide allocator: arena {
        print("inside")
    }
}
```
Output:
```
inside
```

**After** (per spec, compiler not changed yet)
```
void main() {
    let arena = Arena()
    provide alloc: arena {
        print("inside")
    }
}
```
Output:
```
inside

// `provide allocator: arena` is rewritten to `provide alloc: arena` by `bayan format` (BYN1088)
```

`provide alloc:` is the one form; `provide allocator:` is an input form, BYN1088, that `bayan format` and the fix-it rewrite.

## L21: a function parameter's `uses E` is declared by the callee

**Before**
```
public void run(by (() -> void uses net) f) {
    f()
}

void main() {
    print("iftar")
}
```
Output:
```
iftar
```

**After** (per spec, compiler not changed yet)
```
public void run(by (() -> void uses net) f) uses net {
    f()
}

void main() {
    print("iftar")
}
```
Output:
```
iftar

// without `uses net` on `run`: error BYN6014
```

A `public` function with a parameter of function type `uses E` must declare `uses E` itself (BYN6014; Q1318).

## L22: `public const` and `List.contains`, `List.sort`

**Before**
```
const maxGuests: i64 = 40

void main() {
    var guests = [3, 1, 2]
    guests.sort()
    print($"{guests.contains(2)} {maxGuests}")
}
```
Output:
```
warning BYN2311: `guests` is never reassigned; declare it with `let`
  --> tmp/approvals/L22/main.byn:4:9

  4 │     var guests = [3, 1, 2]
    │         ^^^^^^
    │
  help: declare it with `let` to tell the reader the value never changes
    │ 4 │     let guests = [3, 1, 2]
    │   │     +++

error BYN2003: `sort` is not a member of `i32[3]`
  --> tmp/approvals/L22/main.byn:5:12

  5 │     guests.sort()
    │            ^^^^

error BYN2003: `contains` is not a member of `i32[3]`
  --> tmp/approvals/L22/main.byn:6:21

  6 │     print($"{guests.contains(2)} {maxGuests}")
    │                     ^^^^^^^^

✗ build failed: 2 errors, 1 warning
  explain: bayan explain BYN2003
```

**After** (per spec, compiler not changed yet)
```
public const i64 MaxGuests = 40

void main() {
    var guests: List<i64> = [3, 1, 2]
    guests.sort()
    print($"{guests.contains(2)} {MaxGuests}")
}
```
Output:
```
true 40
```

Module-level `public const i64 MaxGuests = 40` is allowed, and `List<T>` has `contains(x)` and `sort()` (Q1316). The Before constant is named `maxGuests` because today `MaxGuests` is BYN2009.

## L23: `never f() fails E`

**Before**
```
union error StopError {
    halted
}

never stop() fails StopError {
    fail .halted
}

void main() fails StopError {
    try stop()
}
```
Output:
```
error: halted
```

**After** (per spec, compiler not changed yet)
```
union error StopError {
    halted
}

never stop() fails StopError {
    fail .halted
}

void main() fails StopError {
    try stop()
}
```
Output:
```
error: halted   // same; a local moved before the call is moved in a handler (BYN2781)
```

`try stop()` propagates the error, and the failing path of a `try` or `catch` on such a call starts from the state before the call (Q1287 (b)).

## L25: `Arena` is `unique`

**Before**
```
void main() {
    let a = Arena()
    let b = a
    print("two handles")
}
```
Output:
```
two handles
```

**After** (per spec, compiler not changed yet)
```
void main() {
    let a = Arena()
    let b = move a
    print("one handle")
}
```
Output:
```
one handle

// with `let b = a`: error BYN2780, fix `let b = move a`
```

`Arena` is `unique`, so `let b = a` is BYN2780 with the fix `let b = move a`, and a use of `a` after the move is BYN2781 (Q1317, answered).

## R5-2: 0025 under 0.4.2
Before: CHANGELOG lists revision 0025 under `[0.4.3]`, and the 027 plan says 026 is not landed. After: it is listed under `[0.4.2]`, and the plan names the part of 026 still partial.

## R5-5: version line and Q114
Before: milestones print `bayan <version> (selfhost)`, and Q114 is open. After: `bayan <version>`, and Q114 is closed in `docs/bayan-questions.md` and `docs/decisions/2026-12-04-018-q114-closed.md`, citing BYN2106.

## Handled on other branches
- N1–N4 (if-let narrowing).
- L15–L19, R5-1, R5-4 and Q1311 (027, concurrency).

## Owner answers, 2026-12-04 evening

- **L11:** BYN2835 names the import the hidden type came from: "`Regex` hides `regex.Regex` (from `import std.regex`)". The source spelling stays `regex.Regex`; `std.regex.Regex` is not used, since it is not what the user types. Compiler change on its own branch, with a `diag/` case.
- **L20:** option (a). The effect names stay short and are a documented exemption to "No abbreviations" (spec §5.2).
- **Doc nits:** the `c#` fence label in L11 Before and the spec §3.10 "C# mapping" table are removed.
- **L22 binding order:** decided 2026-12-04 (owner "L22: yes"): type first for typed locals and loop bindings (`var List<i64> guests = [3, 1, 2]`, `let Grams w = 0g`, `for Item item in items`), with `let`/`var`/`const` as modifiers; untyped `let w = 0g` unchanged. Neon raised the split in `docs/audits/neon-response-2.md` #5. Lands after 0.4.4 (3204 typed `let`/`var` and 79 typed `for` in 908 `.byn` files on dev). A typed local keeps `let`/`var` (owner, 2026-12-04): `i64 n = 0` is an input form that `bayan format` rewrites to `let i64 n = 0`.
