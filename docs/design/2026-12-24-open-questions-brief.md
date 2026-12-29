# Open language questions: decision brief for the owner

Status: open for the owner
Snapshot: 2026-12-24, `dev` at 3686e1ee73, compiler from the 0.5.9 development cycle
Sources: `docs/bayan-questions.md`, `docs/bayan-spec.md` (Appendix A), `docs/decisions/`, `docs/bayan-design-round-4-inventory.md` (answers of 2026-11-06), the coordination board; small programs run on this compiler on 2026-12-24

**59 questions still need your word. 43 more look open in the file and can be closed**, besides the old porting notes (lists at the end).

How to answer: "all as recommended, except …" is enough. Only the first eight need thought. Rows 9–17 are already built the way I recommend; they need a yes, because changing them after 0.5.9 would break code. Nothing in rows 18–59 breaks code if it waits.

"Before 0.5.9" assumes that after this release a change that breaks code is no longer free (roadmap row 12, spec 038).

## All questions

| # | Q | Question | Recommendation | When |
|---|---|---|---|---|
| 1 | Q1320 | May a list be used while a writable view of it is still in use? | No, as the spec says; today it can read freed memory | **Before 0.5.9** |
| 2 | Q1387 | Which form unwraps an optional: `if let x = …` or `… is not null let x`? Two of your records disagree | Keep `if let`; add `case not null let x` for `switch` | **Before 0.5.9** |
| 3 | Q1314 | How far does the fallback after `catch` reach? | Ask for parentheses when it holds a comparison, `&&` or `\|\|` | **Before 0.5.9** |
| 4 | Q60 | Which outside values are marked untrusted? | Mark all of standard input now, arguments and files later | **Before 0.5.9** |
| 5 | Q1391 | Do `\w`, `\d`, `\b` and `\s` in a regex cover all scripts? | Yes, and `\s` too | **Before 0.5.9** |
| 6 | Q1332 | Is `u8(300.0)` an error when compiling? | Yes, like `u8(300)` | **Before 0.5.9** |
| 7 | Q1315 | What counts as a struct that only groups functions? | At least one member, all `static`; build the check now | **Before 0.5.9** |
| 8 | Q1421 | Must a call name a lone argument such as `max`? | No, leave it to the caller | **Before 0.5.9** |
| 9 | Q1327 | Which variants of `if let` exist? | `else if let` yes, `if unlikely let` no | Before 0.5.9, yes/no |
| 10 | Q1324 | In what order are the fields of a struct literal computed? | As written | Before 0.5.9, yes/no |
| 11 | Q1422 | Does `try f with { … }` cover the `with` too? | Yes | Before 0.5.9, yes/no |
| 12 | Q1393 | Do `where` and `first` on a list copy at once, or lazily? | At once | Before 0.5.9, yes/no |
| 13 | Q1389 | Names and rules for C callbacks that carry state | Accept as built | Before 0.5.9, yes/no |
| 14 | Q1375 | How many decimals does `dec.fromF64(2.0, digits: 2)` keep? | Exactly 2 | Before 0.5.9, yes/no |
| 15 | Q1378 | Rounding and printing details of `dec` | Accept as built | Before 0.5.9, yes/no |
| 16 | Q1388 | Which effect does changing the memory limit have? | `env`, no new effect | Before 0.5.9, yes/no |
| 17 | Q1385 | Keep an error that no real build can reach? | Keep | Before 0.5.9, yes/no |
| 18 | Q1390 | What is `File` still missing? | Add "create only if absent" and append | App: Midad, Dalil |
| 19 | Q1392 | What should a folder listing report? | Add macOS hidden files and a faster read | App: Dalil |
| 20 | Q1419 | How does a project name its C glue? | The option on `test` and `run` now, a `package.byn` field later | App: Lawh |
| 21 | Q1402 | Rules for running tasks inside an app's own event loop | Accept as built | App: Lawh, Midad |
| 22 | Q1403 | How does that work on Windows? | A helper thread wakes the app's loop | App: Lawh |
| 23 | Q1377 | Does `price * 3` work when `price` is a `dec`? | Yes, for whole-number literals | Later |
| 24 | Q1376 | What fix is offered for `dec(x)` on a float? | Help text only, no automatic fix | Later |
| 25 | Q1333 | Does `u8.saturatingFrom(300)` accept integers? | Yes | Later |
| 26 | Q1280 | May a parameter list end with a comma? | Yes | Later |
| 27 | Q431 | Can a literal name a type through its module, `geo.Spot { … }`? | Yes | Later |
| 28 | Q1384 | Can constants and types differ per platform? | Constants yes, types no | Later |
| 29 | Q1313 | Can a program write `core.Symbol`? | Yes, once your own `Symbol` may hide it | Later |
| 30 | Q1323 (names) | A function and an import share a name: which wins? | Neither: an error where it is used | Later |
| 31 | Q1323 (null checks) | What ends a null check on a field? | Accept as built | Later |
| 32 | Q344 | Can errors be compared when a case holds a list? | No, keep the error | Later |
| 33 | Q364 | Which named functions can be passed as values? | Accept as built | Later |
| 34 | Q1331 | Where may a function be stored? | Accept as built; widen on request | Later |
| 35 | Q1279 | Is the 60-line limit of the long-function lint adjustable? | No | Later |
| 36 | Q1281 | Does the formatter add blank lines? | No | Later |
| 37 | Q1340 | How is C's `long` handled, 32 or 64 bits by platform? | Keep the strict rule | Later |
| 38 | Q1369 | May a C `long` literal use the target's full width? | No, same rule | Later |
| 39 | Q1360 | What is reported when a C callback leaks? | Accept as built | Later |
| 40 | Q1381 | Three limits on data shared through locks | Keep; relax on request | Later |
| 41 | Q1367 | Can a generic type promise it is safe to send? | Accept as built | Later |
| 42 | Q1160 | Does a date series have an inclusive end? | No | Later, with dates |
| 43 | Q1161 | How is a calendar period stored in Postgres? | Two whole-number columns | Later, with dates Replaced 2026-12-26 by the owner (decision 037): `interval`. |
| 44 | Q1240 | What does zoned time plus a period do? | Step the calendar, then resolve the zone | Later, with dates |
| 45 | Q1241 | When does a day start if midnight happens twice? | At the first one | Later, with dates |
| 46 | Q1242 | Which other date calls take `from:`/`until:`? | None until one is needed | Later, with dates |
| 47 | Q1329 | Can a test table be a constant list of tuples? | Yes, for tests only | Later |
| 48 | Q1330 | Corners of `@pairwise` and `@nightly` | Accept as built; an empty `--only` run should fail | Later |
| 49 | Q1368 | Which code blocks in doc comments are tests? | Accept as built | Later |
| 50 | Q1372 | Do failed array comparisons show a diff? | Yes, together with lists | Later |
| 51 | Q1373 | What do property tests generate and save? | Add enums and text, save failures | Later |
| 52 | Q1374 | What do fuzz tests take and save? | Add bytes, save and replay failures | Later |
| 53 | Q1394 | Where may a test skip itself? | Only directly in the test | Later |
| 54 | Q1288 | Should scripts with several files start faster? | Only if a measurement says so | Later |
| 55 | Q1306 | Which test runs may reuse old results? | Keep the strict rule | Later |
| 56 | Q1328 | How is the AI-tool server found? | Also look beside `bayan` | Later |
| 57 | Q1335 | Leftovers of local dependencies | Accept, add the missing spec row | Later |
| 58 | Q1322 | Ship a second, CPU-tuned download? | No, until a benchmark asks for it | Later |
| 59 | Q1412 | Does every user build run the leak check of the compiler? | No, tests only | Later |

## Part 1: decide before 0.5.9

### 1. Q1320: using a list while a writable view of it is in use

`mutableSpan()` gives a writable view into a list. May the program still use the list while it uses that view?

```bayan
var List<List<i64>> xs = [[1, 2, 3], [4]]
let s = xs.mutableSpan()
let v = xs[0].span
s[0] = [7, 7, 7, 7]              // frees the list `v` points into
let List<i64> other = [8, 8, 8]
print($"{v[0]}")                 // prints 8, from `other`
```

**Today.** This compiles without a warning and reads freed memory; the emitted C releases the old list and then reads through `v`. A variant that writes through a function printed `-2309398628794887286`. Debug mode does not catch either. The direct form, `xs[0] = …`, is refused (BYN3004).

The spec already says no: "While a `mutableSpan()` view is live, no other access to `xs` is allowed" (`docs/bayan-spec.md:2212`). An early record chose to allow reads (Q322, `docs/decisions/2026-11-14-004-answered-questions.md:233`). That was harmless until 0.5.3 began to free replaced values.

| Option | Users | Compiler |
|---|---|---|
| (a) Leave it | Safe-looking code can read freed memory | None |
| (b) Check only arguments of the same call | Closes `show(xs, by: set(s))`, not the program above | Small |
| **(c) Enforce the spec: no use of the list while the view is used later** | Finish with the view first, or take it again. A text search of the compiler, Lawh, Midad and Dalil found no code that gives such a view a name and keeps it | Medium: the view is already tracked for writes; reads must count too |

- **Others:** Rust refuses it. Swift enforces exclusive access. C# allows it because its garbage collector keeps the old list alive.
- **Recommend (c)**, for a writable `dyn ref` as well. It is a memory hole in ordinary code, and closing it later breaks programs.
- **Second half of Q1320:** `greet(names[0], by: rename(ref names[1]))` is refused although the two elements differ. Keep that; allowing it later breaks nothing.
- **Sure:** very, on the hole and the rule. Fairly, on the small migration, since I searched text and did not build the change.

### 2. Q1387: one way to unwrap an optional

You accepted on 2026-12-15 that `X is not null let x` becomes the one form, and that `if let` and `while let` are retired after 0.5.6 (`docs/decisions/2026-12-15-025-byn1093-switch-arms-q1387.md:80`). Appendix A of the spec says an optional binds with `if let` (`docs/bayan-spec.md:3476`). Which one holds?

```bayan
if let guest = find(1) { print(guest) }              // works today
if find(1) is not null let guest { print(guest) }    // accepted 12-15, does not parse
switch find(1) {
    case { } guest: print(guest)                     // works, meant to go away
    case null: print("nobody")
}
```

**Today.** The new form was never built. Since then 0.5.9 gave `if let` ownership of what it binds (Q1417, Q1420), and the guide for AI agents teaches it. A text search counts about 1,140 uses: 638 in the compiler, 335 in Lawh, 159 in Dalil, 4 in Midad, 1 in the library.

| Option | Users | Compiler |
|---|---|---|
| (a) Carry out 12-15 in full | About 1,140 rewrites, mostly by `bayan fix`; docs and guide change again | New pattern, new error, rewrite tool |
| **(b) Keep `if let` and `while let`; add `not null let x` in `switch` arms and nested patterns** | Only `case { } x` changes: about five places here, none in the three apps | The pattern only |
| (c) Change nothing | `case { } x` stays, a form that is an error everywhere else | None |

- **Others:** Swift and Rust use `if let`. C# uses `is { } x`.
- **Recommend (b)**, and correct whichever record loses. It was the runner-up in the review, it gives `switch` a readable form, and it spares the apps a rewrite.
- **Sure:** very, that the records conflict and one must be corrected before the release. Fairly (about two in three) on (b): it changes a choice you made.

### 3. Q1314: how far the fallback after `catch` reaches

```bayan
let on = false
if ready() catch false && on { print("go") }     // prints "go" when ready() is true
if (ready() catch false) && on { print("go") }   // prints nothing
```

**Today.** Everything to the right belongs to the fallback, so the first line means `ready() catch (false && on)`. With numbers the types usually expose the mistake: `assert f() catch 0 == 42` is refused. With `bool` it compiles and takes the wrong branch. The other half of the question, `try f() catch g()`, is already an error (BYN2605).

| Option | Users | Compiler |
|---|---|---|
| (a) Leave it | The trap above stays | None |
| (b) Bind tighter than comparisons, as Zig does | Reads as expected, but silently changes the meaning of existing code | Small |
| **(c) An unparenthesized comparison, `&&` or `\|\|` in a fallback is an error** | Add parentheses. A text search found every such place in the compiler and the apps already has them | Small, with an automatic fix |

- **Others:** Zig's `catch`, Swift's `??` and Kotlin's `?:` all bind tighter than comparisons.
- **Recommend (c).** Nothing changes meaning silently, and (b) stays possible later. Leave `??` alone: it follows C# by decision (spec §6.1).
- **Sure:** very.

### 4. Q60: which outside values are marked untrusted

The spec lists the sources: standard input, command-line arguments, files from user-chosen paths, and more (§15.1). Only part of that is built.

```bayan
let line = Io.stdin.readLine(max: 100) catch return    // marked: Io.run refuses it
let all = Io.stdin.readAll()                           // not marked: Io.run accepts all.value
```

**Today.** `readLine` and `read` mark their text; `readAll`, arguments, files and environment variables do not. The same input is checked or not depending on the call that read it.

| Option | Users | Compiler |
|---|---|---|
| (a) Leave it | An uneven guarantee; closing it later breaks scripts | None |
| **(b) Mark `readAll` and `readAllBytes` now** | Scripts that read all input state why they trust it. None of the three apps calls it | Small |
| (c) Also mark arguments and files now | Nearly every tool changes, and the types that clear the mark (`Arg`, `PathSegment`) do not exist | Large |

- **Recommend (b)**, with arguments and files when those types exist. The first review (2026-12-04) also put standard input first.
- **Sure:** fairly.

### 5. Q1391: regex classes and scripts

```bayan
let word = Regex.parse("\\w+") catch return
print($"{word.matches("سلام")}")           // true
let space = Regex.parse("^\\s$") catch return
print($"{space.matches("\u{00A0}")}")      // false: a no-break space is not \s
```

**Today.** `\w`, `\d` and `\b` cover all scripts since 0.5.7, for Midad's search. `\s` covers ASCII only. `\d` also matches Arabic digits, so check a number with `[0-9]` when ASCII digits are meant.

| Option | Users | Compiler |
|---|---|---|
| (a) ASCII unless asked | Arabic text needs a flag everywhere; Midad breaks | Small |
| (b) As built | `\s` is the odd one out | None |
| **(c) As built, and `\s` covers all white space** | Patterns with `\s` match a few more characters | Small, in the library |

- **Others:** Python, .NET and Rust cover all scripts in all of these. Go and JavaScript use ASCII for `\w` and `\d`.
- **Recommend (c).** An ASCII flag such as `(?a)` can be added later.
- **Sure:** very on `\w`; fairly on `\s`.

### 6. Q1332: a float literal that cannot fit

```bayan
let a = u8(300)      // error when compiling
let b = u8(300.0)    // compiles, then stops every run with a panic
```

- **Options:** (a) keep the panic: no cost, a late surprise. **(b) an error when compiling**: only programs that always crash are refused; eight old test inputs need a rewrite. A separate panic text for "not a number" is optional, and I would skip it.
- **Others:** Go and C# refuse it when compiling.
- **Recommend (b).** **Sure:** very.

### 7. Q1315: structs that only group functions

`Json` holds only functions, so building one makes no sense. You approved an error for that. It is in the spec (`docs/bayan-spec.md:407`) and not in the compiler: `let j = Json { }` compiles today.

```bayan
struct Tools {
    static i64 one() => 1
}
struct Marker {
}
let t = Tools { }      // should be an error, compiles today
let m = Marker { }     // stays legal
```

- **Options:** **(a) at least one member and all of them `static`**: an empty struct stays usable as a marker. (b) An empty struct counts too: markers break.
- **Recommend (a), and build the check before the release**, since it refuses code that compiles now. **Sure:** very.

### 8. Q1421: naming a lone argument

```bayan
string? readLine(i64 max) => null
let a = readLine(max: 4096)
let b = readLine(4096)          // also compiles; 4096 what?
```

- **Options:** (a) a mark in the declaration for "always named": a new rule to learn. (b) A style hint for bare numbers: false alarms on `sqrt(2.0)`. **(c) Leave it to the caller**: no cost.
- **Others:** Swift has the mark, the other way round: `_` means "no name".
- **Recommend (c).** A hint can still come later; a requirement cannot. **Sure:** fairly.

### 9. Q1327: variants of `if let`

```bayan
if let a = find(0) { print("a") } else if let b = find(2) { print($"b {b}") }   // works
if unlikely let c = find(1) { print("c") }                                      // does not parse
```

- **Options:** **(a) as built**: chains work, likelihood words do not combine. (b) Refuse `else if let`: nested blocks instead. (c) Accept likelihood words too: more grammar, little use.
- **Recommend (a)**, if `if let` stays (row 2). Its question about error numbers is settled by the renumbering in 0.5.9. **Sure:** very.

### 10. Q1324: order inside a struct literal

```bayan
struct Pair {
    i64 a
    i64 b
}
let p = Pair { b: next(ref n), a: next(ref n) }   // b gets 1, a gets 2
```

- **Options:** **(a) as written**, built and tested. (b) As declared: reordering fields would change results elsewhere.
- **Others:** Rust and C# go by the written order. For call arguments the spec already says so (§9.4 rule 9); only literals lack the sentence.
- **Recommend (a)** and add the sentence. **Sure:** very.

### 11. Q1422: `try` and `with`

```bayan
let a = try load() with { port: 2 }
```

`with` checks the new value, and that check can fail. Does `try` cover it?

- **Options:** **(a) yes**, as built this week. (b) No: write `try (load() with { … })`, against the rule that parentheses hide a failure.
- **Recommend (a).** **Sure:** fairly.

### 12. Q1393: list queries

```bayan
let List<i64> xs = [3, 1, 2]
let big = xs.where(it > 1)          // a new list, at once
let one = xs.first(it > 2)          // a copy, or null
```

**Today.** Results are copies made at once. A list whose elements own other lists is refused (BYN2784); use a loop. `sort(by: (a, b) => a.age < b.age)` was settled on 2026-12-18.

- **Options:** **(a) as built**: simple, costs memory in long chains. (b) Lazy: cheaper chains, but the result depends on a list that may change. The `where` line in §16 still says lazy.
- **Others:** Swift, Kotlin and JavaScript lists copy at once; C# and Rust are lazy.
- **Recommend (a)** and correct §16. A lazy form can come under another name. **Sure:** fairly.

### 13. Q1389: C callbacks that carry state

```bayan
let Reserved<UnregisterKey<IView>> reserved = Callbacks.reserve(Owned(Canvas { name: title }))
// give reserved.key to C, then:
let view = reserved.arm(ViewRef { slot: slot }, unregister: detach)
```

The spec named only part of this. The rest was chosen while building: `reserved.key`, `arm`, `permanent()`, and the kind of key read from the declared type.

- **Options:** **(a) accept the names**: no cost; about 20 lines in Lawh use them. (b) Rename: only cheap now.
- **Recommend (a).** The missing kinds (one-shot, posted from another thread) are additions. **Sure:** fairly.

### 14. Q1375: decimals kept from a float

```bayan
print($"{dec.fromF64(2.0, digits: 2)}")            // 2.00
let big = dec.tryFromF64(1e27, digits: 2)          // null: no room for two decimals
```

- **Options:** **(a) exactly the digits asked**: money prints as expected; huge values fail. (b) Drop trailing zeros: `2`. (c) Keep fewer digits when full: a silent loss.
- **Recommend (a).** A change would alter printed output. **Sure:** very.

### 15. Q1378: other `dec` details

```bayan
print($"{1dec / 3dec} {10dec / 4dec} {1.5dec.rounded(digits: 2)}")
// 0.3333333333333333333333333333 2.5 1.5
```

**Today.** Division, remainder and rounding mostly follow C#'s `decimal`. Zero is never negative. Unary `+`, `{d, digits: 2}`, sorting a `List<dec>` and C number types do not work with `dec`.

- **Options:** **(a) accept the arithmetic; add printing and sorting on request**: no cost now. (b) Specify different rounding: only free before the release.
- **Recommend (a).** **Sure:** very on the arithmetic. I would add `{d, digits: 2}` first, since prices need it.

### 16. Q1388: the effect of changing the memory limit

```bayan
public void small() uses env { Memory.setLimit(1000000000) }
```

- **Options:** **(a) `env`**, as built: one effect fewer to learn, slightly loose. (b) A new `memory` effect: more exact, but every list of effects grows for one rare call.
- **Recommend (a).** Mutation test runs keep their 2 GB default. **Sure:** fairly.

### 17. Q1385: an error no real build reaches

A program with `comptime if` on a machine Bayān does not support gets its own error (BYN2906). No compiler runs on such a machine, so only a test reaches it.

```bayan
comptime if Target.os is .macos { … }   // error only when there is no known target
```

- **Options:** **(a) keep**: one number and one page. (b) Remove it: a new platform port would then fail in the C compiler.
- **Recommend (a).** Decide before the renumbering, so a dropped code does not get a new number. **Sure:** fairly.

## Part 2: behind requests from the apps

Every ask on the board is marked "not blocking" for current work, so none of these stops an app today. All are additions and can follow 0.5.9.

### 18. Q1390: what `File` is missing (Midad, Dalil)

You kept the defaults on 2026-12-18 (decision 032, item 5), to be reopened by a reasonable ask. Midad asked on 2026-12-22 for a file that is created only if it does not exist.

```bayan
let f = Io.create("notes.tmp") catch return     // empties a file another program just made
```

- **Options:** (a) Keep: Midad cannot promise that two programs never overwrite each other's temporary file. **(b) Add "create only if absent" and append**: two small calls on every system. (c) Also add locks, folder sync and truncation: more design.
- **Others:** Rust has `create_new`, Python the mode `x`, C# `CreateNew`.
- **Recommend (b).** Dalil lists exclusive create for its path to 1.0 too. Marking file contents untrusted follows row 4. Close errors, large Windows file ids and the drive cache stay as they are. **Sure:** very.

### 19. Q1392: folder listings (Dalil)

```bayan
let entries = Fs.entries("d") catch return
for e in entries {
    print($"{e.name} {e.size} {e.hidden}")
}
```

**Today.** A file hidden with `chflags hidden` on macOS is shown as not hidden. I checked this. Sizes of folders and links are 0, a link reports its own date, and the whole folder is read first. Dalil measured 4.5 to 9.0 s over 340,159 items by the per-name method, against about 2 s in bulk.

- **Options:** (a) Keep, as on 2026-12-18. **(b) Read macOS folders in bulk, which also brings the hidden flag**: same call, more system code. (c) Also stream huge folders: a second call to design.
- **Recommend (b)**; (c) only when a real folder needs it. **Sure:** very.

### 20. Q1419: C glue in a project (Lawh)

```sh
bayan cc -c glue.m -o glue.o
bayan build --link-object glue.o     # works; `bayan test` has no such option
```

- **Options:** **(a) The option on `run`, `test` and `dist` too**: small; long command lines. (b) A line beside the C declarations: needs a path per platform. **(c) A `package.byn` field listing C sources**: best for users; needs design.
- **Others:** Go compiles C files of a package by itself; Zig lists them in its build file.
- **Recommend (a) next, then (c).** Without (a), a project with glue cannot run its tests. Lawh also asked for bundled C sources, such as tree-sitter, which (c) answers. **Sure:** fairly.

### 21. Q1402: tasks inside an app's own event loop (Lawh, Midad)

```bayan
provide io: Io.Hosted(by: host) { … }    // the app's loop calls Io.turn()
```

**Today.** The runtime owns `host`. `wake()` may be called from another thread, which nothing checks. One turn resumes at most 64 tasks. If the outer block itself waits and nothing can run, the program panics.

- **Options:** **(a) accept as built**: no cost. (b) Borrow the host: no box, more rules. (c) Limit a turn by time: smoother frames, less predictable. (d) Wait forever instead of panicking: hides mistakes.
- **Recommend (a).** Lawh's sources do not use it yet; revisit when they do. The docs should say that `wake()` may only post a message. **Sure:** fairly.

### 22. Q1403: the same on Windows (Lawh)

Today both calls panic on Windows.

```bayan
provide io: Io.Hosted(by: host) { … }    // Windows: "not built on Windows yet"
```

- **Options:** **(a) A helper thread waits and wakes the app**, as on the other systems: one more hand-over per event. (b) The app's thread waits for windows and files together: no extra thread, but Bayān must then own the wait, and apps already have a loop.
- **Recommend (a).** **Sure:** somewhat; build a small trial first.

**Asks with no question number.** These also wait on the board and may need one: builder lambdas that change app state (Lawh's first wish), callbacks that promise not to block, handing a large list to a task without copying it (Lawh and Dalil), and reading an error case's name (Dalil).

## Part 3: can wait

### Numbers and `dec`

**23. Q1377: whole-number literals beside a `dec`.**

```bayan
let price = 1.50dec
let total = price * 3        // error today; write 3dec
let dec none = 0             // error today
```

(a) Keep: explicit, noisy. **(b) Literals adopt `dec`**: exact and safe; one more literal rule. (c) Variables convert too: hides a conversion. C# does (c). **Recommend (b)**, since other literals already adapt. Sure: fairly.

**24. Q1376: the fix for `dec(x)` on a float.** Today the suggested fix is `dec.fromF64(x, digits: n)`, where `n` is a placeholder that does not compile.

```bayan
let d = dec(x)     // error; suggested text needs a real number for n
```

(a) Keep: an editor may insert code that fails. **(b) Say it in the help only**: no cost. (c) Assume 2 digits: a guess about money. **Recommend (b).** Sure: fairly.

**25. Q1333: clamping integers.**

```bayan
let a = u8.saturatingFrom(300.0)   // 255
let b = u8.saturatingFrom(n)       // error for an integer n
```

(a) Floats only. **(b) Integers too**: small. **Recommend (b)**: it completes the set beside `u8(n)` and `u8.tryFrom(n)`. Sure: very.

### Syntax and names

**26. Q1280: a comma after the last parameter.**

```bayan
void book(
    i64 room,
    i64 nights,      // error today; allowed in calls and lists
) { }
```

(a) Keep. **(b) Allow**: a small parser and formatter change; shorter diffs. Rust, Go, Kotlin and TypeScript allow it. **Recommend (b).** Sure: very.

**27. Q431: a literal through its module.**

```bayan
import geo
let p = geo.Spot { a: 1 }       // does not parse
type GeoSpot = geo.Spot         // workaround
```

(a) Keep the workaround. **(b) Allow it**: the parser must tell it from a block. **Recommend (b)**: the workaround is needed exactly when two modules share a name. Sure: fairly.

**28. Q1384: constants and types per platform.**

```bayan
comptime if Target.os is .macos {
    const i64 scale = 2
} else {
    const i64 scale = 1         // error: declared twice. Functions work
}
```

(a) Functions only: write `i64 scale() => 2`. **(b) Constants too**: medium. (c) Types too: two layouts under one name, larger. **Recommend (b), on request.** Sure: fairly.

**29. Q1313: writing `core.Symbol`.** You approved that your own type may hide a built-in name. That is not built: your own `Symbol` cannot be constructed today.

```bayan
struct Symbol {
    i64 a
}
let core.Symbol s = "a"         // error today
```

(a) Never legal. **(b) Legal**: small. **Recommend (b), built together with hiding**; otherwise the built-in becomes unreachable. Sure: fairly.

**30. Q1323 (names): a function and an import share a name.**

```bayan
import kit.ui.text
string text(i64 n) => $"{n}"
print($"{text.width()}")        // error: names both
```

(a) The import wins. (b) The function wins. **(c) An error at the use**, as built; its help offers `import … as`. **Recommend (c).** Sure: very.

**31. Q1323 (null checks): what ends a check on a field.**

```bayan
if s.count is not null {
    s.count += 1                // the check still holds
}
```

**(a) As built**: adding to the value or changing its content keeps the check; `take()` and a capture end it. (b) Every assignment ends it: refuses the line above. **Recommend (a).** Sure: very.

**32. Q344: comparing errors that hold a list.**

```bayan
union error ListError {
    bad(List<i64> items)
    other
}
bool isOther(ListError e) => e == .other     // works
bool same(ListError a, to ListError b) => a == b    // error
```

**(a) Keep the error.** (b) Compare the case only: two different errors look equal. (c) Compare what can be compared: surprising. **Recommend (a).** Sure: very.

**33. Q364: named functions as values.** A function whose failures are not listed, or that takes `ref`, `out` or `move`, cannot be passed by name; wrap it in a lambda.

```bayan
i64 load(i64 n) fails => n
let (i64 -> i64) f = load       // error: list the failures
```

**(a) Accept**: no cost. (b) Work out the failures: larger, and a body change would change the type. **Recommend (a).** Sure: fairly.

**34. Q1331: where a function may be stored.**

```bayan
struct Rule {
    (i64 -> bool) accepts       // allowed; also list elements and map values
}
```

Optionals, tuples and results are refused; `dyn (i64 -> bool)` covers what captures values. **(a) Accept, widen on request.** (b) Allow all places now: larger checks. **Recommend (a).** Sure: fairly.

**35. Q1279: the long-function lint.** It fires above 60 lines and is off by default.

```bayan
lints: ["functions.length": .warning]        // no way to say 80
```

**(a) Fixed.** (b) `.warning(80)`: every lint then wants a number. **Recommend (a).** Sure: fairly.

**36. Q1281: blank lines from the formatter.** The style proposal shows blank lines between steps of a function; the formatter never adds them.

```bayan
let order = load(id)
let total = price(order)        // no blank line is added before or after
```

**(a) Keep.** (b) Add them by rule: a tool cannot see a paragraph. **Recommend (a).** Sure: very.

### C and callbacks

**37 and 38. Q1340 and Q1369: C's `long`.** It has 32 bits on Windows and 64 elsewhere.

```bayan
let a = c_long(3000000000)      // error on every system
let all = ~c_ulong(0)           // all bits, right everywhere
```

**(a) A literal must fit 32 bits everywhere, and raw bit conversion is refused**, as built: the code means the same on every system. (b) Check against the target: more programs pass, but they fail on another system. (c) Always 64 bits: wrong for C on Windows. **Recommend (a) for both.** Relaxing later breaks nothing. Sure: very.

**39. Q1360: leaked callbacks.** Debug builds print one line per callback that C still holds at exit.

```text
callback leak: reserved at view.byn:12
```

**(a) Accept as built**, with the rules for late and repeated releases. (b) Another format or a panic. **Recommend (a).** Sure: fairly.

### Tasks and sharing

**40. Q1381: three limits around locks.**

```bayan
add(ref g.value)                          // refused: g.value is a list under a lock
g.value.append(1)                         // fine
for s in stats { let n = s.hits.add(1) }  // refused: would count on a copy
```

The third limit: generic code that holds a lock is checked once, for all types. **(a) Keep**: some extra lines. (b) Lift the first two: larger changes in how values move between tasks. **Recommend (a), and lift the first when an app hits it.** Sure: fairly.

**41. Q1367: a generic type that may cross tasks.**

```bayan
@sendable struct Box<T> { T value }       // checked again for each T
```

**(a) As built**; a hand-written promise (`because "…"`) is refused on generic types. (b) A condition on `T`: more to write. (c) Never on generic types. **Recommend (a).** Sure: fairly.

### Dates, not built yet

Only `Uptime` and `Instant` exist today, so nothing can break. The spec already holds these texts; one "yes" covers all five. These examples do not run yet.

```bayan
start.series(by: 1mo, until: end)     // Q1160
meeting + P1M                         // Q1240: same clock time next month
day.startOfDay(at: zone)              // Q1241
```

- **42. Q1160.** **(a) `until:` only.** (b) Add `through:`: a second form. Recommend (a). Sure: fairly.
- **43. Q1161.** **(a) Two columns, months and days**: can be sorted and summed. (b) Text such as `P1Y2M3D`: one column, opaque. Recommend (a). Sure: somewhat; look again when Postgres support is built. Replaced 2026-12-26 by the owner (decision 037): `interval`.
- **44. Q1240.** **(a) Move the calendar date, then find the matching moment in the zone.** (b) Refuse, and make people convert. Recommend (a). Sure: very.
- **45. Q1241.** **(a) The first of the two midnights.** (b) Fail: callers must handle a rare case. Recommend (a). Sure: very.
- **46. Q1242.** **(a) No further calls until a program needs one.** (b) Add a set now. Recommend (a). Sure: very.

### Tests

**47. Q1329: a table of cases.**

```bayan
const i64[2] sizes = [1, 2]                  // works with @cases(sizes)
const (i64, i64)[2] pairs = [(1, 2), (3, 6)] // error
```

(a) Single values only: write tuples in the attribute. (b) Allow constant lists of tuples everywhere: larger. **(c) Let the test read any constant value**: contained in tests. **Recommend (c)**, also from other files of the module; the spec's own example needs it. Sure: fairly.

**48. Q1330: `@pairwise` and `@nightly`.**

```bayan
@pairwise
test "parses" (Currency c, bool negative) { … }     // bool and enums only
```

**(a) Accept as built.** (b) Add number ranges, or mix with `@cases`: more rules. **Recommend (a), with one fix:** `bayan test --only <nightly test>` without `--nightly` runs nothing and reports success; it should fail. Sure: fairly.

**49. Q1368: code in doc comments.** A code block with no tag or the tag `bayan` runs as a test.

````bayan
/// ```
/// print($"{1 + 1}")
/// // prints: 2
/// ```
````

**(a) As built.** (b) Only when tagged: fewer surprises, fewer tests. Rust does (a). **Recommend (a).** Sure: fairly.

**50. Q1372: diffs for arrays.** A failed `assert [1, 2] == [1, 3]` shows only `false`. (a) Keep. **(b) Show the first differing element**: needs a printer for lists, which lists need anyway once they have `==`. **Recommend (b), in one step with lists.** Sure: fairly.

**51. Q1373: property tests.**

```bayan
property "doubling" (Qty q) { assert doubled(q) == q.value * 2 }
```

They make whole numbers and `bool`, run 100 cases, and save nothing. (a) Keep. **(b) Add enums, text and simple structs, and save the smallest failing case beside the package**: medium. **Recommend (b)**; saved failures come first. Sure: fairly.

**52. Q1374: fuzz tests.**

```bayan
fuzz "counts fields" (string line) { let n = fieldCount(line) }
```

They take text only, run 500 fixed inputs, and save nothing for good. (a) Keep. **(b) Add bytes, a longer nightly run, and replay of saved findings**: medium. (c) Guide inputs by coverage, as Go does: large. **Recommend (b).** Sure: fairly.

**53. Q1394: skipping a test.**

```bayan
test "needs macOS" { Test.skip("needs macOS") unless Target.os is .macos }
```

**(a) Only directly in the test**, so cleanup always runs. (b) From helpers too: needs a way to unwind. **Recommend (a).** Sure: very.

### Tools

**54. Q1288: scripts with several files.** `bayan run script.byn` skips the check phase only when the script imports no file of its own. **(a) Keep.** (b) Remember all files by content: medium. **Recommend (a)** until a normal script loses more than 0.1 s. Example: `import helpers` in the script. Sure: fairly.

**55. Q1306: reusing test results.** The opt-in cache of the compiler's own suite refuses parts that read four kinds of undeclared files, such as `tmp/golden-programs`. **(a) Keep refusing**: slower, never wrong. (b) Excuse them one by one: faster, with a risk of stale passes. **Recommend (a).** Sure: fairly.

**56. Q1328: finding the AI-tool server.** `bayan mcp` uses `$BAYAN_MCP`, then the search path. **(a) Also look beside `bayan`, and ship it there.** (b) Keep. **Recommend (a)**: it then works after a plain install. Sure: fairly.

**57. Q1335: local dependencies.** `bayan deps` works, and five details are open: two help texts, one missing row in the spec's command table, no editor support, one extra cache miss. **(a) Accept, add the row, leave editor support as a task.** (b) Change the wording rule for two verbs. **Recommend (a).** Example: `bayan deps --dep kit=/path/kit`. Sure: very.

**58. Q1322: CPU-tuned downloads.** Builds run on any CPU of their platform by default, and `--cpu native` tunes them. You left open whether releases also ship a tuned binary. **(a) No.** (b) Yes: twice the downloads and tests, and a wrong pick crashes. **Recommend (a)** until a benchmark shows a gain. Sure: fairly.

**59. Q1412: the compiler's own leak check.** It stops a build when the compiler forgot to release a value; `BAYAN_VERIFY_OWNERSHIP=1` turns it on. (a) On for everyone: a compiler gap stops a user's build. **(b) On in our tests only**, as now. **Recommend (b).** Sure: fairly.

## Decided, but still to build before 0.5.9

These need no answer. They refuse code that compiles today, or are bugs, so they belong before the release.

- **Checks in `expects` must not have side effects** (Q1273, scheduled by you on 2026-11-12). A check that prints still compiles.
- **Groups of functions cannot be constructed** (row 7).
- **`bayan clean` on Windows can delete the wrong files** (Q1084): a link to a folder is followed, and the target's content removed. Read from the code (`src/driver/cache.byn:103`, `runtime/bayan-rt.c:5592`), not run on Windows.

Two more are decided but break nothing: the message for `expects` still says `requires` (Q1272, yes on 2026-11-16), and `public const` in a module does not compile although spec §4.2 allows it (Q1316, Q520).

## Can be closed now

### Shown as open, but settled

| Q | Why it can be closed | Evidence |
|---|---|---|
| Q64 | `take()` on whole structs: no, optionals cover it | your answer of 2026-11-06, `docs/bayan-design-round-4-inventory.md:189` |
| Q66 | A limit of a debug check, not a choice | listed in `docs/bayan-guarantees.md`, *Known holes* |
| Q68 | Law wording narrowed to types with `.copy` | inventory:190 |
| Q69 | `(move x) switch` stays | inventory:151; the short form is BYN2782 today |
| Q70 | Guards stay read-only | inventory:153 |
| Q78 | Borrows stay tracked per variable, with a trigger to reopen | inventory:265 |
| Q81 | Built; only conversion of old messages is left | the entry itself |
| Q160 | C declarations work | `docs/STATUS.md:76`; `run/extern-c-null` |
| Q342 | Stays refused, revisited with typestate | inventory:191 |
| Q365, Q366 | Message wording and dump format shipped as chosen; nobody asked for more | the entries |
| Q367 | Built; its last part answered 2026-12-18 | the entry; `run/lambda-into-ref-this-builder` |
| Q370 | A nested name may not hide an outer one | law L014 records the tested shapes |
| Q371 | One ordered `Map` | inventory:141 |
| Q415 | A test note; no choice in it | the entry |
| Q430 | `--package` exists | inventory:79; `src/driver/build.byn:159` |
| Q1007 | `const os = Target.os` is now refused with and without `--target` (BYN2219), so the mismatch it describes is gone | two small programs of mine; `comptime if` covers the need (spec 031) |
| Q1084 | A bug, not a choice (see above) | `src/driver/cache.byn:103` |
| Q1094, Q1219 | About comparing with the C# compiler, now removed | commit 930ba7deb; tag `csharp-final` |
| Q1099, Q1156 | Compiler internals; no visible effect | the entries |
| Q1243 | Only a planned help text | the entry |
| Q1272 | Decided: say `expects` | `docs/decisions/2026-11-16-006-after-022-roadmap-decisions.md:279` |
| Q1273 | Decided: build the check | `docs/decisions/2026-11-14-004-answered-questions.md:919` |
| Q1278 | The format shipped in every release since | commit 2b80105c71 |
| Q1285, Q1286, Q1310 | Records of test differences | the entries |
| Q1289 | Writable views need a `var` | spec:2212; `docs/decisions/2026-12-04-018-q114-closed.md:11`; `diag/span-arg-not-a-place` |
| Q1311 | Decided 2026-12-06 and built | `docs/specs/027-concurrency/027-tasks.md:634`, `:640` |
| Q1316 | `sort()` shipped, `sort(by:)` is stable, `public const` is in the spec; the rest is work | spec:726, spec:2200 |
| Q1334 | Closures shipped in 0.5.7: `dyn (A -> B)`, a captured `var` moves in | spec:646 |
| Q1379 | C function pointers in C structs shipped in 0.5.8 | `run/ffi-clayout-function-field`; a small program of mine ran. Spec:2739 is out of date |
| Q1380 | Unviewed buffers are freed; the rest belongs to owned text | `docs/memory-leaks.md:113`, `:184`; spec 033 |
| Q1383 | Built as described | the entry |
| Q1386 | `bayan lsp` runs the checker; only editor features are left | `src/driver/lsp.byn:134`; decision 2026-12-15-028 |
| Q1396 | Both entries built or answered | decision 2026-12-18-032, item 4 |
| Q1399 | Its remaining leaks are work | the entry (narrowed) |
| Q1406 | The mapping is in the spec; only Windows work is left | spec:2029 |
| Q1407 | On by default since this week | decision 2026-12-19-033, P3; `changelog.d/2026-12-24-own-name-labels.md` |
| Q1411 | Answered; the result cache it waited for exists | `CHANGELOG.md:88` |
| Q1420 | Fixed; one check is left as work | the entry |

### Porting notes (specs 009 and 010)

Q431 (except row 27), Q450, Q460, Q461, Q463, Q470, Q471, Q473, Q475, Q476, Q485, Q490, Q491, Q496, Q520, Q522, Q544, Q547, Q550, Q551, Q552, Q562, Q605–Q609, Q645, Q703 and Q720. They compare with the removed C# compiler or describe temporary helpers; Q547 was fixed in bd83c46404. Move them to a record as one block.

### Already marked answered, fixed or closed

They only need to move to `docs/decisions/`: Q114, Q1284, Q1287, Q1312, Q1317, Q1319, Q1321, Q1326, Q1341, Q1365, Q1366, Q1370, Q1371, Q1395, Q1397, Q1398, Q1400, Q1401, Q1404, Q1405, Q1408, Q1409, Q1410 and Q1413–Q1418.

### Repairs in the file itself

- Q1323 names two different questions, and Q1380 and Q1396 each have two entries.
- Nine entries carry a list number that differs from their heading: Q1278–Q1281, Q1285, Q1331–Q1333 and Q1335.
- Entries Q1394, Q1396 and Q1413–Q1422 have no heading of their own.

## What I checked, and what I did not

I ran about 125 small programs on that development build, and read the entries, decisions, spec sections and board lines they cite. I did not run a test suite, build the compiler, or test on Windows or Linux. Counts of uses are text searches, so they are estimates. Statements about other languages are from memory.
