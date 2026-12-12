# Plan 032: release the `List`/`Map` storage list-drop missed (Q1380 leftovers other than `StrBuf`)

Status: implemented on `feat/drop-leftovers`, not merged.
Release: unscheduled
Sources: brief `docs/handoffs/2026-12-12-1000-ccc-drop-leftovers.md`; plan 031 (`2026-12-11-031-list-drop.md`, landing
`c55a83fa03`); Q1229, Q1380, Q745; spec §3.11, §9.3, §9.4; spec 030 R7; coordination board lines 18 and 29 (Lawh heap,
Midad per-frame RSS).

## Problem

Plan 031 releases `List` and `Map` storage held by locals and struct fields. Four kinds still leak, named at its
landing: (1) optionals, unions and tuples that hold one (directly or through a struct); (2) call results never bound
(`f().length`, `g(h())` into a plain parameter, a discarded `f()`); (3) the element replaced by `m[k] = v` and
`xs[i] = v`; (4) generator locals and `scope` body locals. Each leaks a whole buffer per use; Midad still grows about
1.2 KB per frame.

## Design

One mechanism, plan 031's: the `LFiber` `.release` statement, its per-type helper `bynh_rel_<T>` (cprint/drop.byn), the
`.releaseLocal` cleanup and the moved-from clear (`ldForget`). Nothing new at run time.

- **What owns storage** (`ltree.ownsHeap`, and the checker's twin `t25FreesStorage`): adds optionals, tuples, fixed
  arrays and unions (non-error) with such a part, at any depth. The helper releases an optional's value when it has one,
  a tuple's items and an array's elements last first, a union's payload fields of the case its tag names, last first.
  Since the checker already treats these types as `unique` (§3.11), every copy is BYN2780 and every move is tracked, so
  the plan 031 rules apply unchanged: an owning local releases at scope end, `move`/`return`/`fail` payloads clear it,
  assignment releases the old value. The region rule of plan 031 (assigning over an owning place is a structural change,
  §9.4 rule 5) extends with it.
- **Temporaries.** A use that only borrows a call result marks the call (`ldMarkTemporary`); its lowering holds the
  result in a temporary, registered as a `.releaseLocal` cleanup of the current scope (so `return`, `?`/`try`,
  `continue` release it) and released at the end of the statement (`ldEndTemporaries`, which also drops the cleanup).
  Borrowing uses: a builtin member's receiver (not `take()`), a field, tuple item, index or map index read, a plain or
  `in` argument of a Bayān function, its receiver without `move this`, a statement of its own; in each case only when the
  use's result is a plain value or nothing (`plainValue`), reached from the call through field, tuple item, index and map
  index reads. A unique part of the temporary cannot leave the statement without a copy (BYN2780); a string or a span
  might, so those uses keep the old leak. Statements that hold temporaries run once per arrival: `let`/`var`, an
  expression, an assignment, `return`, `fail`, `if`.
- **Elements.** `ldStablePlace` (the places plan 031 releases before an assignment) adds fixed-array elements and map
  entries. For `m[k] = v` the map and key are held once (`hoistLvalue`, without a pointer temporary), the release goes
  through the slot (which inserts the key with an empty value when it was missing, as the store would), and the store
  goes through the original `m[k]` node so the debug checker's entry claim and the lock-content relocation stay.
- **`scope` bodies.** `t56LowerScope` keeps one more scope level below the scope's exit; a local of the body's own block
  registers its release there, so it runs after the join (a child may borrow it until then), on the normal exit, after
  an early exit's join and after a cancel's jump to the scope's end.

## Checker changes

- `t25FreesStorage` walks the same types as `ownsHeap`, so assigning over an optional, tuple, union or array that holds
  storage while a borrow of its root is alive is BYN3004 (plan 031's rule, wider).
- A pattern binding that borrows its subject (`switch x`, `x is …`, `if let v = x`) and holds `List` or `Map` storage
  shares the subject's storage. It is recorded as a share of the subject's place (`t25NoteShare`: a loan on the binding
  itself); an assignment that frees the subject's place, a place containing it or a part of it, while the binding is
  used again, is BYN3004 naming the subject's root (`t25ShareChanges`). Only those assignments count, and values
  computed from the binding carry no loan, so `if (o.caps is { } c) { copy = copyStrings(c) }` followed by changes of
  `o` stays accepted. Without it, `if let cur = o { o = null; use(cur) }` would read freed storage; the same hole
  existed for structs under plan 031 (`switch h { case { xs: let xs }: h.xs = …; use(xs) }`, ASan use after free).
  A first try that lent the subject's root to the binding through its borrow (`lendBorrow`) flagged six sites of the
  compiler's own sources: the root's owner and scope region flowed through call summaries into values derived from
  the binding.

## Owner changes

| Kind | Where the value changes owner | Action | Where |
|---|---|---|---|
| 1 | scope end of an optional, union, tuple or array local (any exit) | drop | `ldNoteDrop` (via `ownsHeap`) |
| 1 | `move x`, `return x`, `fail .e(x)` of such a local | zero `x`; the new owner drops | `ldLowerMove`, `ldHandOver` |
| 1 | assignment over such a local, field, tuple item or element (`o = null`, `h.extra = …`) | drop the old value first | `ldBeforeAssign` |
| 1 | `switch move s` of a union | zero `s`; owning bindings drop their parts | plan 031 (unbound parts still leak) |
| 1 | `switch s`, `if let x = o`, `s is …` | skip (bindings borrow) | |
| 1 | struct field of such a type | dropped with the struct | `bynh_rel_<struct>` |
| 2 | call result read by a borrowing use whose result is plain or nothing | drop at statement end (or in the exit's cleanups) | `ldTemporary`, `ldEndTemporaries` |
| 2 | call result bound, returned, stored, passed to `move` | skip (the new owner drops) | |
| 2 | call result in a loop condition, `for` iterable, `switch`/`if let` subject, `assert`, or under a string/span result | skip (leak as before) | |
| 3 | `m[k] = v` (map of an owning type) | drop the entry's old value first (an inserted empty one: nothing) | `ldStablePlace` `.builtinCall` |
| 3 | `a[i] = v` on a fixed array; `xs[i] = v` on a list (plan 031) | drop the old element first | `ldStablePlace` `.index` |
| 3 | `m[k] = v` on a map inside a lock's or `Arc`'s content | skip (its slot relocates the key each time) | `ldInShared` |
| 4 | local of a `scope` body's own block | drop after the join, on every exit | `ldNoteDrop`, `t56LowerScope` |
| 4 | local of a block nested in a `scope` body; assignment inside a `scope` body | skip (a child may borrow it; the block may run again before the join) | `ldNoteDrop`, `ldBeforeAssign` |
| 4 | generator local | not reachable: spec 030 R7 rejects it (BYN2844); temporaries are not held in a generator (its frame may be copied between steps) | `ldTempsAllowed` |
| — | `StrBuf` | skip (Q1380 proper, owner decision) | |

## Tests

`run/list-drop-composite`, `run/list-drop-temporary`, `run/list-drop-element`, `run/list-drop-scope-body` (one per
kind, `// mode: debug`: the ownership checker panics on a second owner); ASan clean in debug, safe and fast.
`diag/composite-assign-while-borrowed` for the two checker rules. Four bound
blocks `bound: drop-leftovers: …` in `src/driver/bounds.byn` (one per kind, 64 MB): peaks 3,920 / 3,148 / 6,224 /
2,540 KB (Linux x86-64, safe). Break-check: without the statement-end release of temporaries (`ldEndTemporaries`, file
18,574 → 18,480 bytes) the temporaries bound fails at 785,804 KB and the other three pass.

Goldens rewritten (driver from the emitter commit): 33 emit-c and 9 cli emit-C cases, `emit/run-c.sha256`; `run/`
(715), `diag/` (1415), `sem/` (6350) unchanged otherwise. The driver's self-build (`build --emit-c` of `src/driver`)
peaks at 1,015,976 KB, as before (1,014,732 KB): the compiler's own lists are mostly in arenas.

## Left open

`StrBuf` (Q1380); `Owned<T>`, `Result` and error values holding a list; parts a `switch move` arm does not bind; call
results in loop conditions, `for` iterables, `switch`/`if let` subjects, or read into a string or span; locals of
blocks nested inside a `scope` body and assignments inside one; maps in a lock's content assigned over. The share
check is at the subject's granularity, as the root-level BYN3004 is for spans: changing another field of a struct whose
part a binding holds is also reported.
