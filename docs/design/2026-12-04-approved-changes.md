# Approved changes of 2026-12-04: before and after

Snapshot: 2026-12-04; not maintained. Current text: `docs/bayan-spec.md`

Status: reference, as of 2026-12-04. Not spec; see revision 0028.

For the owner's review. Each section is one approved id of this branch (revision 0028). **Before** is the real output of the dev compiler (`bayan-stage1 run`) on the program shown. **After** is what the spec now says; the compiler is not changed yet, so After is "per spec, compiler not changed yet". Programs are in `tmp/approvals/<id>/main.byn` (not committed).

## L3: `if let` leaves the deferred list
Before: Appendix B lists `if let` as deferred. After: Appendix B no longer lists it, with the note "`if let` left this list: approved 2026-11-15."

## L4: a required parameter after the object takes a particle or its own name
**Before**
```
i64 readLine(i64 max) { return max }
let n = readLine(max: 4096)
```
Output: `4096` (the compiler already accepts it; BYN5006 is still reported by the lint for some shapes).

**After** (per spec, compiler not changed yet)
```
i64 readLine(i64 max) { return max }
let n = readLine(max: 4096)     // label fixed at the declaration
```
The label is a particle when one fits the parameter's role, otherwise the parameter's own name, and BYN5006 no longer reports a missing particle (Q1312).

## L5a: `const` in the §11 table
**Before**
```
const i32 N = 3
```
Output: `error BYN1043: i32 N is an input form; write const N: i32`. The §11 table wrote `const N: i32`.

**After** (per spec, compiler not changed yet)
```
const i32 N = 3
```
The §11 table writes `const i32 N`, type first like every other declaration.

## L5b: module-scope `private`
**Before**
```
private i64 iftarCount() { return 3 }

void main() {
    print($"{iftarCount()}")
}
```
Output: `3`. §4.1 did not say what `private` means at module scope.

**After** (per spec, compiler not changed yet)
Same program, same output. §4.1 calls module-scope `private` "file-private": another file of the module cannot use `iftarCount`.

## L5c: your module wins over `core`
**Before**
```
struct Symbol {
    i64 id
}

let s = Symbol { id: 1 }
```
Output: `error BYN2114: Symbol is not a struct` (the compiler uses `core`'s `Symbol`).

**After** (per spec, compiler not changed yet)
The program compiles with its own `Symbol` and the warning BYN2834 at the declaration. String literals still make `core.Symbol`, and diagnostics print `core.Symbol`.

## L5d: `void cancel(this)`
**Before**
```
struct Task {
    i64 id

    void cancel(this) {
        print("cancelled")
    }
}
```
Output: `error BYN1061: this without a state is the default receiver`. The 027 plan wrote `public void cancel(this);` and `Sender<T> share(this)`.

**After** (per spec, compiler not changed yet)
```
struct Task {
    i64 id

    void cancel() {
        print("cancelled")
    }
}
```
The plan writes `void cancel()` and `Sender<T> share()`. The spec itself never had the example.

## L5e: the §1 line about C#
**Before**
```
§1: A zero-allocation subset of C# is valid Bayan.
```
Not a program, so no compiler output.

**After** (per spec, compiler not changed yet)
```
§1: (line deleted)
```
Bayān is described by its own rules only.

## L6: lambda parameters are names only
**Before**
```
let f = (i64 x) => x + 1
```
Output: `error BYN1001: expected a lambda parameter name, found i64 x`.

**After** (per spec, compiler not changed yet)
Same error; §3.16 no longer allows "typed or not", so §3.16 and §7 agree.

## L7: float to integer traps
**Before**
```
let f = 3000000000.0
let n = i32(f)
print($"{n}")
```
Output: `2147483647` (saturates).

**After** (per spec, compiler not changed yet)
`i32(f)` traps because `f` is out of range, in every build mode, and `nan` traps too. `i32.saturatingFrom(f)` gives `2147483647`, and `nan` gives `0`.

## L8: `try` is a prefix operator over its postfix chain
**Before**
```
i64 count(string s) fails ParseError {
    return try i64.parse(s)
}

void main() fails ParseError {
    assert try count("42") == 42
    let total = try count("1") + try count("2")
}
```
Output: `error BYN1054: try covers count("42") == 42, which cannot fail` and `error BYN1054: try covers count("1") + try count("2"), which cannot fail`.

**After** (per spec, compiler not changed yet)
Both lines compile: `try` covers `count("42")` only, and each failing operand of `+` carries its own `try`. `try loadConfig().port` and `f(try g())` are legal. `try (a() + b())` and `try !f()` are BYN1054 (fix: `!try f()`).

## L9: English naming rules are public-API lints
**Before**
```
public List<Token> sorted(this) {
    return []
}
```
Output: `error BYN1061: this without a state is the default receiver`.

**After** (per spec, compiler not changed yet)
The example is written `public List<Token> sorted()`. BYN5001 (`-ed`) is a lint for public package API only (Q1319).

## L11: shadow warning and namespace structs
**Before** (namespace struct)
```
struct Json {
    static i64 one() { return 1 }
}

let j = Json {}
```
Output: builds and runs (`built`; plus an unrelated BYN5014 warning on `one`).

**Before** (shadow)
```
import std.regex

struct Regex {
    i64 id
}

let r = Regex { id: 1 }
```
Output: `1`, no warning.

**After** (per spec, compiler not changed yet)
`Json {}` and `Json()` are BYN2836. The `struct Regex` declaration draws the warning BYN2835 naming the import, and `regex.Regex` still reaches the imported type. `as` against unit suffixes is held.

## L13: prose translation is post-1.0
Before: §22 had no timing and the roadmap had no row. After: §22 is "(post-1.0)", the roadmap has row 11 and the milestones line says the same.

## L14: BYN7011 explain page
Before: one example (`charge`). After: a second example, `payAndLog(ref Order.placed o)` against `Order.paid payAndLog(move Order.placed o)`.

## L20: `provide alloc:` is the one form
**Before**
```
let arena = Arena()
provide allocator: arena {
    print("inside")
}
```
Output: `inside`.

**After** (per spec, compiler not changed yet)
`provide alloc: arena { … }` is the form. `provide allocator:` is an input form, BYN1088, and the fix-it rewrites it.

## L21: a function parameter's `uses E` is declared by the callee
**Before**
```
public void run(by (() -> void uses net) f) {
    f()
}
```
Output: compiles, then runs `iftar`.

**After** (per spec, compiler not changed yet)
`run` is BYN6014 until it is written `public void run(by (() -> void uses net) f) uses net`.

## L22: `public const` and `List.contains`, `List.sort`
**Before**
```
var guests = [3, 1, 2]
guests.sort()
print($"{guests.contains(2)}")
```
Output: `error BYN2003: sort is not a member of i32[3]` and the same for `contains`. The constant must also be named `maxGuests`: `MaxGuests` is BYN2009.

**After** (per spec, compiler not changed yet)
`public const i64 MaxGuests = 40` is a module-level constant, and `List<T>` has `contains(x)` and `sort()` (Q1316).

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
Output: `error: halted`.

**After** (per spec, compiler not changed yet)
Same behaviour. The spec now states that `try stop()` propagates and that the failing path starts from the state before the call (Q1287 (b)).

## L25: `Arena` is `unique`
**Before**
```
let a = Arena()
let b = a
print("two handles")
```
Output: `two handles`.

**After** (per spec, compiler not changed yet)
`let b = a` is BYN2780 with the fix `let b = move a`, and a later use of `a` is BYN2781 (Q1317).

## R5-2: 0025 under 0.4.2
Before: CHANGELOG lists revision 0025 under `[0.4.3]`, and the 027 plan says 026 is not landed. After: it is listed under `[0.4.2]`, the plan names the part of 026 still partial.

## R5-5: version line and Q114
Before: milestones print `bayan <version> (selfhost)`, and Q114 is open. After: `bayan <version>`, and Q114 is closed in `docs/decisions/2026-12-04-018-q114-closed.md` citing BYN2106.

## Handled on other branches
- N1–N4 (if-let narrowing).
- L15–L19, R5-1, R5-4 and Q1311 (027, concurrency).
