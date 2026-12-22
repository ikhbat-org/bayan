# Text and memory in Bayān: before and after 0.5.8

Status: 0.5.8 parts on `worker/leak-058`, in the release being cut; the `Text` part is a draft (spec 033)
Release: 0.5.8
Created: 2026-12-22
Snapshot: 2026-12-22; section 5 is planned for 0.6 or later

## In short

- **You write the same code.** 0.5.8 adds no syntax for this. The compiler now frees text and buffers that 0.5.7 leaked.
- **What 0.5.8 covers:** text and buffers that stay inside one function, are only read, or are handed back as a `StrBuf`.
- **What it does not cover:** text stored in a struct field, or in a list that a function returns. The type `string` does not
  say who owns the text, so the compiler keeps it rather than risk freeing text still in use.
- **What closes the rest** is a new type, `Text`, for text a place owns. That one does change how code looks. It is a draft.

## 1. Measured

Each program below was built from the same source by both compilers and gives the same output with both. The numbers are
bytes still allocated at exit (LeakSanitizer, Linux), for the whole run.

| Program | 0.5.7 | 0.5.8 |
|---|---:|---:|
| Invoice pages, a `StrBuf` returned by a helper (100 pages) | 203,200 | 0 |
| Log label from a helper, kept in a local (1,000 calls) | 32,000 | 0 |
| Formatted price inside a longer `print` (1,000 lines) | 16,000 | 0 |
| CSV row, a local list of text (1,000 rows) | 48,000 | 0 |
| Ticket numbers found by a regex in fresh text (100 days) | 35,200 | 0 |
| Session status, a text field that is replaced (1,000 times) | 16,000 | 16,000 |
| File names, a list of text returned by a function (100 lists) | 15,936 | 15,936 |
| Customer record with a text field (1,000 records) | 16,000 | 16,000 |
| File names again, with an arena per list | 410,272 | 0 |

## 2. Code that no longer leaks

**An invoice renderer.** A helper builds a page and hands the buffer back.

```bayan
StrBuf render(i64 number, by i64 lines) {
    var page = StrBuf()
    page.append($"Invoice {number}\n")
    for i in 0..lines {
        page.append($"item {i}: {i * 25} EUR\n")
    }
    return page
}

let page = render(n, by: 50)
bytes += page.length
```

- Before: `page` was never freed, so every invoice stayed in memory.
- After: `page` is freed when its block ends. The same holds for a `StrBuf` in a list, or one passed by `ref`.
- `page.finish()` text stays valid after the buffer is gone, as before. That block is then kept, not freed.

**A request log.** A helper returns text it just built.

```bayan
string label(in Request r) => $"{r.method} {r.path} -> {r.status}"

let line = label(in r)
width += line.length
```

- Before: `line` leaked on every request.
- After: the compiler sees that `label` always builds new text and that `line` is only read, and frees it with the block.

**A log line.** The same helper pattern, used straight inside other text.

```bayan
string money(i64 cents) => $"{cents / 100} EUR"

print($"order {id}: {money(id * 1999)}")
```

- Before: the text from `money` leaked on every line.
- After: it is freed at the end of the statement. So is the chosen side of `{paid ? money(total) : "open"}`.

**A CSV row.** Cells are collected in a local list, then read.

```bayan
var cells = List<string>()
cells.append($"order-{id}")
cells.append($"{id * 3} pcs")
cells.append($"{id * 75} EUR")
for cell in cells {
    total += cell.length
}
```

- Before: the list's storage was freed, but each cell's text leaked.
- After: the cells are freed with the list, because every item is new text and nothing keeps one.

**Finding ticket numbers.** The matches point into the text they were found in.

```bayan
for m in ticket.findAll(message(day)) {
    count += 1 if (m.group(0) ?? "").length > 0
}
```

- Before: `message(day)` leaked, because the matches still point into it.
- After: it lives until the function's block ends and is then freed. If the function could store a match somewhere
  longer-lived, the text is kept as before.

## 3. When the compiler keeps the text

Small differences decide it. In each pair, the first line is freed and the second is kept.

| Freed | Kept | Why it is kept |
|---|---|---|
| `let s = label(in r)` then `s.length` | `let s = label(in r)` then `names.append(s)` | `names` may outlive `s` |
| `cells.append($"{id} pcs")` | `cells.append(name)` | `name` may belong to someone else |
| `for cell in cells { … }` | `return cells` | the caller now has the text, and its type does not say so |
| `print($"{money(5)}")` | `status = money(5)` | the field may hold a literal next time |
| `show(money(5))`, which only reads it | `put(slots, by: money(5))`, where `slots` is a `Span<string>` | `put` can store it in the caller's array |

The rule behind the table: a missed release costs memory, and a wrong one lets a program read freed memory. So where the
compiler cannot prove that the text is unused, it keeps it.

## 4. Code that still leaks in 0.5.8

**A session cache.** Text in a field is replaced.

```bayan
struct Session {
    string status
    i64 hits
}

s.status = $"seen {i} times"
```

`status` may hold a literal, a slice of a larger text, or new text. All three have the type `string`, so the old value cannot
be freed safely. Lists of text returned by a function and records with text fields have the same problem.

**What to do today.** Put an arena around work that builds a lot of such text. It frees everything at once:

```bayan
let arena = Arena()
provide alloc: arena {
    for name in fileNames(month) {
        width += name.length
    }
}
```

This is new in practice: 0.5.7 did not free the arena itself, so the same code leaked more than it saved (section 1). A long-lived
field such as `status` has no good answer until `Text`.

The leaks that CI knows about are listed by test case, with their byte counts, in `scripts/hardening/lsan-ratchet.tsv`. CI
fails if one grows.

## 5. The next step: `Text` (draft, spec 033, 0.6 or later)

`string` stays the type for reading text. `Text` is the type for owning it.

| | 0.5.8 | With `Text` (draft) |
|---|---|---|
| Field | `string status` | `Text status` |
| Replace it | `s.status = $"seen {i} times"` (old text leaks) | `s.status = $"seen {i} times"` (old text is freed) |
| Helper that builds text | `string label(in Request r)` | `Text label(in Request r)` |
| List it returns | `List<string> fileNames(i64 month)` | `List<Text> fileNames(i64 month)` |
| Helper that only reads | `void greet(string name)` | unchanged; it takes a `Text` too |
| Store a slice | `s.status = line.trimmed()` | `s.status = line.trimmed().copy()`; without `copy` it is a compile error |

The session cache would become:

```bayan
struct Session {
    Text status
    i64  hits
}

s.status = $"seen {i} times"    // frees the old status, then stores the new one
```

- The signature now says who owns the text, for the compiler and for the reader.
- Code that only reads text does not change.
- `bayan fix` is meant to rewrite existing programs.
- Open in the draft: whether the change comes in one step or per module, and how `Map` keys and C calls take part.

## 6. Two faults found on the way

- **The regex panic.** In debug builds, two `findAll` loops stopped with "second owner of `List<i64>`". There was no second
  owner: the check did not see that `return best`, a list returned as an optional list, hands the list over. The check is
  fixed. Safe and fast builds do not run it.
- **Text freed too early.** 0.5.8 development builds freed the text in `put(slots, by: money(5))` while the caller's array
  still pointed to it. The same happened through a list copied by `appendAll` or `replace`, a span returned by a function
  value, a storing function held by an object behind an interface, an error's payload, a narrowed optional, a type
  parameter and more: 51 test programs in all. 0.5.7 frees none of them early, and no release has the fault. The compiler
  used to look for stores and free the text when it found none. Now it keeps the text unless the types leave no room to
  store it, or the called function's own code shows that it only reads it. The tests `run/temp-stored-through-span`,
  `run/temp-stored-through-result` and `run/temp-stored-out-of-sight` cover the forms found.
