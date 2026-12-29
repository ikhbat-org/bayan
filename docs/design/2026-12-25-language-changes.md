# Bayān 0.5.9: what the language looks like after the open-questions answers

Status: for the owner's review
Snapshot: 2026-12-25, `feat/059-language-answers`, compiler from the 0.5.9 development cycle

 Every change here can be reversed or altered.
Sources: `docs/design/2026-12-24-open-questions-brief.md`, two independent reviews (mine and Neon's), branch `feat/059-language-answers`.

Both reviews agreed with the recommendation on all 59 rows, so nothing is waiting on a disagreement. To reverse a change, name its number.

Most examples are small programs modeled on everyday app code; 1b is Midad's own code.

**What these changes do to the apps.** I ran `bayan check` with the old and new compiler on Midad, Dalil and Lawh's 55 programs (not their tests). One new error, in Midad (1b). Dalil and Lawh report the same errors as before; Dalil stops on the `Time` rename of decision 035, which could hide later errors.

## Changes that can break existing code

### 1. A list is out of reach while a writable view of it is live (row 1, Q1320, BYN3008)

Before: compiles, and `first` reads freed memory.

```
var List<List<u8>> pages = [[1, 2], [3]]
let writable = pages.mutableSpan()
let first = pages[0].span          // a second way into the list
writable[0] = [9, 9, 9, 9]         // frees what `first` points at
print($"{first[0]} {pages.length}")
```

After: `pages` in the third line is an error. Read before taking the view, or use the view.

```
var List<List<u8>> pages = [[1, 2], [3]]
print($"{pages[0][0]} {pages.length}")
let writable = pages.mutableSpan()
writable[0] = [9, 9, 9, 9]
```

This is the widest change. It covers writable slices, a list passed as `Span<T>`, views returned by calls and writable `dyn ref`. Other fields of the same struct stay usable.

### 1b. A method that replaces a field ends borrows of it (row 1, Q1436, BYN3004)

Midad, `src/window/blame.byn:95`. `say` assigns `diff` while the loop walks `diff.hunks`.

Before: compiles. It is safe only because the `return` follows at once.

```
for hunk in diff.hunks {
    break if hunk.liveStart > line
    if line < hunk.liveUntil {
        say(diff.isCoarse ? "Too much changed to find this line in git" : "This line is not committed yet")
        return false
    }
    old = line - hunk.liveUntil + hunk.baseUntil
}
```

After: BYN3004. Leave the loop first (this form checks clean on a copy of Midad):

```
var string why = ""
for hunk in diff.hunks {
    break if hunk.liveStart > line
    if line < hunk.liveUntil {
        why = diff.isCoarse ? "Too much changed to find this line in git" : "This line is not committed yet"
        break
    }
    old = line - hunk.liveUntil + hunk.baseUntil
}
if why != "" {
    say(why)
    return false
}
```

The same holds for a pattern binding: `if let ns = names { reset(); ns[0] }`, where `reset()` replaces the field `names`, is BYN3004 (spec §9.4 rule 5). Use `ns` before the call, copy it (`ns.span.copy()`), or take it (`names.take()`).

### 2. `case not null let x` replaces `case { } x` (row 2, Q1387)

Before:

```
switch find("Amal") {
    case { } guest: print(guest.name)
    case null: print("no such guest")
}
```

After (`bayan fix` rewrites it):

```
switch find("Amal") {
    case not null let guest: print(guest.name)
    case null: print("no such guest")
}
```

`if let guest = find("Amal")` is unchanged. This differs from your 2026-12-15 record on one point: that record and another disagreed, and the answer keeps `if let`.

### 3. A comparison, `&&` or `||` after `catch` needs parentheses (row 3, Q1314, BYN1094)

Before: compiles and prints `overwrite` for a read-only file, because it means `exists(…) catch (false && !readOnly)`.

```
if exists("notes.txt") catch false && !readOnly {
    print("overwrite")
}
```

After: say which you mean.

```
if (exists("notes.txt") catch false) && !readOnly {
    print("overwrite")
}
```

`bayan format` adds the parentheses that keep the old meaning, so check what it writes. The apps already write it the safe way, e.g. Dalil's `menu-bar.byn:126`: `(ui.table.role(f) catch Role.generic) != Role.textInput`.

### 4. All of standard input is untrusted (row 4, Q60)

Before: a path read from a pipe goes straight to `git`.

```
let text = Io.stdin.readAll()
return if !text.isOk
let _ = try Io.run("git", args: ["add", text.value])
```

After: BYN2786 until you say why it is safe.

```
let text = Io.stdin.readAll()
return if !text.isOk
let path = text.value.trustUnchecked() because "a path typed by the person running the tool"
let _ = try Io.run("git", args: ["add", "--", path])
```

`readAllBytes` is the same. Arguments and files are not marked yet.

### 5. A constant that does not fit is a compile error (row 6, Q1332, BYN2203)

Before: builds, then panics on every run.

```
const i64 maxTiles = 300
print($"{u8(maxTiles)}")
```

After: BYN2203 at compile time. To clamp, say so.

```
const i64 maxTiles = 300
print($"{u8.saturatingFrom(f64(maxTiles))}")   // 255
```

This also covers `u8(300.0)`, `u8(-1.0)`, `u8(200 + 100)` and `i32(1.0 / 0.0)`.

### 6. A struct of only `static` members is never constructed (row 7, Q1315, BYN2836)

Before:

```
struct Paths {
    static string config() => "~/.config/dalil"
}

let paths = Paths {}
print(Paths.config())
```

After: delete `let paths = Paths {}`. A struct with no members at all can still be constructed.

## Changes in behavior, no change to code

### 7. `\s` in a regex matches all Unicode spaces (row 5, Q1391)

```
let blank = Regex.parse("^\\s$") catch return
blank.find("\u{3000}") is not null     // before: false; after: true
```

U+00A0, U+3000 and the vertical tab now match, as `\w`, `\d` and `\b` already cover all scripts.

### 8. `Fs.entries` reports files the Finder hides (row 19, Q1392)

```
for e in try Fs.entries(dir) {
    continue if e.hidden       // before: dot files only; after: also `chflags hidden` files on macOS
    print(e.name)
}
```

### 9. `bayan test --only` that would run nothing now fails (row 48, Q1330)

```
bayan test --only 'sizes'              # every match is @nightly
# before: passes, having run nothing
# after:  fails (exit 2) and says to run them with --nightly
```

### Also

- Spec text only: struct literal fields are computed in written order (Q1324), and `where` and `select` on a list are no longer called lazy (Q1393).
- Bug fixed: `catch (Set.variant)` of a set's only case inside a `void` function no longer stops with an internal error.

## Confirmed as built (rows 9–17)

No code changes. They are listed because reversing one after 0.5.9 would break code.

| Row | What you are confirming | Looks like |
|---|---|---|
| 9 | `else if let` exists; `if unlikely let` does not | `else if let b = backup { use(b) }` |
| 10 | Literal fields run as written | `Pair { second: next(), first: next() }` calls for `second` first |
| 11 | `try` covers the `with` check | `let b = try a with { size: 0 }` |
| 12 | `where` and `first` on a list copy at once | `let open = tasks.where(t => !t.done)` |
| 13 | C callbacks that carry state: names as built | `reserved.key`, `arm`, `permanent()` |
| 14 | `dec.fromF64(2.0, digits: 2)` keeps two places | prints `2.00` |
| 15 | `dec` rounding and printing as built | |
| 16 | Changing the memory limit needs `env` | `void main() uses env` |
| 17 | Keep the unreachable-target error (BYN2906) | |

Row 8 (Q1421): naming a lone argument stays optional, so `max(limit)` is still allowed.

## Agreed but not built (rows 18–59)

Nothing in these breaks code if it waits. The brief has each question. The ones you will notice when written: `price * 3` on a `dec` (23), a trailing comma in a parameter list (26), `geo.Spot { … }` (27), per-platform constants (28) and diffs for failed list comparisons (50).
