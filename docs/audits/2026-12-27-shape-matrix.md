# Shape matrix (plan 062 item 0.2), 2026-12-27

Status: 22 of 220 programs leak (and 16 live controls); no AddressSanitizer error on this branch.
Release: unscheduled
Sources: `docs/plans/2026-12-27-062-memory-safety-plan.md` item 0.2; `tools/fuzz/shape-matrix.byn`; a run on wp1.

`tools/fuzz/shape-matrix.byn` writes 220 small programs: value kind (string, list, map, struct, optional, tuple, closure, dyn;
borrow only: span) x way to move or borrow it (return, through a parameter, `ref` field, `ref this`, writable view, the view
through a local, narrowed optional, lambda capture, `spawn`, `join`, `for` over a returned list, `catch`, default interface
method) x variant (`own` moves an owned value; `borrow` views a list or `StrBuf`). Each must be refused or run clean under
ASan + LeakSanitizer.

```
BAYAN_EXE=<compiler> bayan run tools/fuzz/shape-matrix.byn [-- --only <text>]
```

What a verdict means:
- **clean**: the program reached its last statement, exited with the LeakSanitizer exit code the tool sets (86), and LeakSanitizer reported the 7,777-byte canary the tool plants in every
  binary and nothing else. Without ASan the build fails; without LeakSanitizer (macOS) the program is `not checked`.
- **refused**: the compiler exited 1 with lifetime or borrow codes only, and accepted the same program with the source declared
  first in `main` (its live control). The control is run too.

The `borrow` cells are not all dangling-borrow coverage. In the 12 `borrow` ways other than `loop`, the source dies before the
last read, so they must be refused. In the 9 `*-loop-borrow` cells the source is a temporary that lives through the loop, so
they cover a live borrow only.

There is no `span-join-borrow` cell: a view returned by `t.join()` borrows the task, so it has no live control. The first
version of the matrix generated it and counted its refusal; it was not evidence about the source's lifetime.

## Result (stage 1 of this branch, wp1, Linux)

220 programs: 91 clean, 107 refused (BYN3305: 98, BYN3306: 9), 22 failing, 0 not checked. No ASan error.

- All 107 refusals are checked, not sampled: each one's first error says `src` does not live long enough (or is returned
  past its function), and each one's live control is accepted. No generated program in the count is invalid.
- No `own` program is refused.
- Of the 107 live controls, 91 run clean and 16 leak: the 12 `string-*-borrow` ways (not `loop`), and
  `{list,map,closure,dyn}-narrowed-borrow`. Same causes as below.

It is not wired into a sanitizer gate, because it does not pass.

Installed 0.5.8 (before the Q1444 fix), `--only span-`: `span-view-borrow`, `span-viewlocal-borrow` and `span-narrowed-borrow`
are each `asan heap-use-after-free`, so the matrix finds plan 062 item 0.1's hole. (0.5.8 numbers its refusals differently, so
they show there as "not a safety code".)

## Failing shapes

| Programs | Count | Cause | Status |
|---|---|---|---|
| `string-*-own` (all 13 ways) | 13 | a `string` local holding interpolated text is not released | known kind: `docs/memory-leaks.md` Q1400, spec 033 |
| `{list,map,struct,optional,tuple,closure,dyn}-narrowed-own` | 7 | a store through a narrowed optional does not release the element it overwrites | **new** |
| `string-loop-borrow` | 1 | a temporary `StrBuf` whose `.view` was taken is not freed | known: `docs/memory-leaks.md` spec 036 R1 (`strbuf-own-views`) |
| `closure-loop-borrow` | 1 | a temporary that a `var` local's value borrows is never released | **new** |
| live controls: `string-*-borrow` | 12 | a `StrBuf` whose `.view` was taken is not freed | known: spec 036 R1 |
| live controls: `{list,map,closure,dyn}-narrowed-borrow` | 4 | the narrowed store above | **new** (same cause) |

## Minimal repros (each leaks under `-fsanitize=address`)

Narrowed store, 32 bytes (the same store into a `List` that is not optional is clean):

```
void main() {
    var List<List<i64>>? held = [[1, 2, 3]]
    if held is not null {
        held[0] = [4, 5, 6]
        print($"{held[0][0]}")
    }
}
```

Temporary borrowed by a `var`, 32 bytes:

```
List<i64> fresh() => [4, 5, 6]
List<ReadOnlySpan<i64>> wrap(ReadOnlySpan<i64> s) => [s]
void main() {
    var xs = wrap(fresh().span)
    for i in 0..xs.length {
        print($"{xs[i][0]}")
    }
}
```

String local, 16 bytes:

```
void show(i64 n) {
    let v = $"n{n}"
    print(v)
}
void main() {
    show(4)
}
```

Viewed temporary `StrBuf`, 17 bytes:

```
StrBuf fresh() {
    var b = StrBuf()
    b.append("456")
    return move b
}
i64 size(string s) => s.length
void main() {
    let n = size(fresh().view)
    print($"{n}")
}
```
