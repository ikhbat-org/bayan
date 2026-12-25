---
name: bayan
description: Write, fix and test Bayān (.byn) code. Use when a task touches .byn files or a package.byn, or asks for a Bayān program, script or library.
---

# Writing Bayān

Bayān compiles to native programs. It reads like C# at first sight, and most mistakes come from trusting that. There are no classes, no garbage collector, no exceptions, no `async` and no semicolons.

## Work loop

1. `bayan check <path>` after each change. It reports every error with a fix. A file is checked together with the other `.byn` files of its directory, so give an experiment its own directory.
2. `bayan explain BYN5005` for any code you do not know. Read it before guessing a second time.
3. `bayan test`, then `bayan format`. `bayan fix` applies the fixes of the style lints.
4. For a name in the standard library, search the project or the spec for a use of it. Do not invent members.

`bayan new <name>` creates a project, `bayan run <file>` runs a script.

## Declarations

Types come first. `let` is the default, `var` is for what changes. A newline ends a statement.

```bayan
struct Point {
    f64 x
    f64 y = 0.0

    f64 lengthSquared() => x * x + y * y

    void shift(ref this, by f64 dx) {
        x += dx
    }
}

enum Level {
    low
    high
}

union Shape {
    circle(f64 radius)
    square(f64 side)
}

f64 area(Shape shape) => shape switch {
    .circle(let radius) => 3.14159 * radius * radius,
    .square(let side)   => side * side,
}

var p = Point { x: 1.0 }
p.shift(by: 2.0)
let level = Level.high
print($"{p.lengthSquared()} {area(.square(side: 3.0))} {level == .high}")
```

- A method that changes its value says `ref this`.
- `switch` as an expression comes after the subject and covers every case.
- Strings have no `+`: write `$"{a}{b}"`. In a loop, append to a `StrBuf` and call `finish()`.
- Write a condition's guard after the statement when it is short: `return 0 if xs.length == 0`.

## Labels at the call

The first required parameter is the object and needs no label. Every later one has a label that each call must write: a particle before the type (`from`, `to`, `until`, `through`, `at`, `by`, `for`, `as`, `with`, `into`), or else the parameter's own name.

```bayan
void transfer(i64 amount, from string payer, to string payee, i64 fee) {
    print($"{amount} {payer} {payee} {fee}")
}

i64 clamp(i64 value, from i64 low, through i64 high) => value < low ? low : value > high ? high : value

transfer(5, from: "Amal", to: "Badr", fee: 1)
print($"{clamp(12, from: 0, through: 10)}")
```

- `through` is only for the last value of a range. Scratch state is `with`, a container the call fills is `into`.
- `true` and `false` are always passed by name: `sort(xs, descending: true)`.
- A parameter is read-only. `ref` lets the function change it, and the argument is written `ref x` too. Never write `in`: it is the default.

## Optionals and errors

`T?` holds a value or `null`. A function that can fail says `fails E`, and each call that can fail needs its own `try` or `catch`.

```bayan
union error OrderError {
    empty
    tooMany(i64 count)
}

i64 counted(i64 count) fails OrderError {
    fail .empty if count == 0
    fail .tooMany(count: count) if count > 100
    return count
}

i64 total(i64 a, i64 b) fails OrderError {
    let first = try counted(a)
    let second = try counted(b)
    return first + second
}

i64? firstEven(List<i64> xs) {
    for x in xs {
        return x if x % 2 == 0
    }
    return null
}

let sum = total(2, b: 3) catch 0
let none = counted(500) catch -1
if let even = firstEven([1, 4, 6]) {
    print($"{sum} {none} {even}")
}
print($"{firstEven([1]) ?? -1}")
```

- `try` covers the call after it and its chain: `try load().port`, `try f() + 1`. Each failing operand needs its own: `try f() + try g()`. `try (f() + 1)` does not compile.
- `fail` raises an error and `return` gives a value. They are not interchangeable.
- A result may not be dropped: use it or write `let _ = f()`.
- `panic` is for bugs. It ends the program and cannot be caught.

## Memory and ownership

`List`, `Map`, `StrBuf`, files, channels and tasks have one owner. They are never copied silently.

```bayan
struct Ledger {
    List<i64> rows

    void add(ref this, i64 row) uses alloc {
        rows.append(row)
    }
}

List<i64> doubled(List<i64> xs) uses alloc {
    var result = List<i64>()
    for x in xs {
        result.append(x * 2)
    }
    return result
}

var ledger = Ledger { rows: [] }
ledger.add(4)
let copy = ledger.rows.copy()
let taken = ledger.rows.take()
print($"{copy.length} {taken.length} {ledger.rows.length} {doubled(taken)[0]}")
```

- `move x` hands a local over. Using `x` afterwards is an error.
- `x.f` cannot be moved out of its owner. `x.f.take()` moves the value out and leaves an empty one; `.copy()` duplicates it.
- A `string` or `Span` is a view. It may not outlive what it points into, and its owner may not change while the view is in use. The usual fix is `.copy()`.
- While a writable view (`mutableSpan()`, a writable slice, `dyn ref`) is in use, do not read or view its source another way (BYN3008). `move this` needs a value you own, not a field or element.
- `defer` runs a statement when the scope ends. Files and tasks close themselves.

## Functions as values

A plain function parameter (`i64 -> i64`) is for the call only. To store a function, take `dyn`, and write `move` on a lambda that captures. Calling a `dyn` may change what it captured, so its owner is a `var`.

```bayan
struct Button {
    dyn(() -> i64) clicked
}

i64 twice(i64 n, with (i64 -> i64) f) => f(f(n))

Button button(move dyn(() -> i64) action) => Button { clicked: move action }

let step = 3
print($"{twice(1, with: x => x + step)}")
var ok = button(move () => step * 2)
print($"{ok.clicked()}")
```

## Effects

A public function lists what it does: `uses alloc, fs, net, clock, random, env, process, console, suspend`. No `uses` means it does none of these. Private functions, tests and scripts infer it. The package's `capabilities` limit the whole program: when the compiler says an effect is not allowed, first ask whether the function should do it at all.

## Tasks

There is no `async`. A `scope` starts tasks with `spawn` and waits for all of them.

```bayan
i64 work(i64 n) => n * n

scope {
    let a = spawn work(3)
    let b = spawn work(4)
    print($"{a.join() + b.join()}")
}
```

A task is joined at most once: a second `join` panics.

## Tests

Tests stand beside the code in `<name>.test.byn`, or in `tests/`.

```bayan
i64 half(i64 n) => n / 2

@cases((4, 2), (9, 4))
test "half rounds down" (i64 n, i64 expected) {
    assert half(n) == expected
}
```

`assert` takes any condition and prints the value of each part when it fails. Compare whole values rather than one field at a time.

## C# habits that do not compile

| Not this | This |
|---|---|
| `class`, `new T()` | `struct`, `T { field: value }` |
| `var` for everything | `let`, and `var` only for what changes |
| `throw`, `try { } catch { }` | `fail .case`, `try f()`, `f() catch fallback` |
| `a + b` on strings | `$"{a}{b}"` |
| `foreach (var x in xs)` | `for x in xs` |
| `for (int i = 0; i < n; i++)` | `for i in 0..n` |
| `xs.Add(x)`, `xs.Count` | `xs.append(x)`, `xs.length` |
| `x != null` | `x is not null`, or `if let y = x` |
| `case { } y:` on an optional | `case not null let y:` |
| `Time.now()` | `Instant.now()`, with `uses clock` |
| `f() catch false && ok` | `(f() catch false) && ok` |
| `async`, `await` | `scope { spawn … }`, `join()` |
| `int`, `long`, `double` | `i32`, `i64`, `f64` |
| `ToString()` | `$"{x}"` |
