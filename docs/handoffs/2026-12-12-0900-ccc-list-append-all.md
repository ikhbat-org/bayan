# Brief (ccc): `List<T>.appendAll(ReadOnlySpan<T>)` and `List<T>.reserve(n)`
Status: queued
Release: next after 0.5.2
Sources: ~/Developer/ikhbat.org/coordination.md (2026-12-11 midad → bayan line), docs/bayan-spec.md §naming grammar (l.~2118 lists `appendAll(xs)`)

**Branch:** `feat/list-append-all`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal
Midad (an editor written in Bayān) appends spans onto existing lists one element at a time. Measured on v0.5.1,
default mode: 100 MB by an `append` loop 231 ms, `span.copy()` 8 ms, but `copy()` only makes a fresh list. Both
`xs.appendAll(span)` and `xs.reserve(n)` answer BYN2003 today. Add:

- `appendAll(ReadOnlySpan<T> items)` on `List<T>`: mutating, returns `void`; grows once to `len + items.len`, then one
  bulk copy (`memcpy`-class for plain element types; element-wise for types that own storage, matching how `copy()`
  handles them). The naming grammar already reserves `appendAll(xs)` (spec, the table with `append(x)`,
  `prepend(x)`, `insert(x, at:)`); a `List<T>` argument must also work wherever a list converts to `ReadOnlySpan<T>`
  today (check how `sumSpan(list)`-style calls convert; do not add a second overload if the conversion exists).
- `reserve(i64 n)` on `List<T>`: mutating, returns `void`; ensures capacity `>= len + n` (say in the report whether you
  picked `len + n` or `n` and why, from how `StrBuf` or any existing capacity API in `src/` or `lib/std` names it; if none
  exists, pick `n` additional, as Rust's `Vec::reserve`). Negative `n` panics with a message in the style of the other
  list bounds panics.
- `xs.appendAll(xs)` (a span of the same list) must be correct: either the borrow checker rejects it (BYN3004-style,
  show the diagnostic) or the runtime copies before growing. Say which.

## How
1. Read `AGENTS.md`, `docs/memory-leaks.md`, the spec sections on `List<T>` methods (grep `removeLast`, `copy(` in
   `docs/bayan-spec.md`), and `src/semantics/builtins.byn` around `case "append": return BuiltinMethod` (l.~1967,
   `member: .listAdd`). Follow `.listAdd` and `.listCopy` through `src/emitter/` (grep `listAdd`, `listCopy`) to the runtime
   helpers (`bynh_add_list_*` in the emitter's helper generator; `runtime/bayan-rt.c` growth function).
2. Add the two members end to end: builtin table, emitter lowering, helper (`bynh_addall_list_<T>`, `bynh_reserve_list_<T>`
   or the closest existing naming), the sabk/native backend if it has a list-method table (grep `listAdd` in `src/sabk`; if
   sabk lacks `append` too, leave it and say so). Allocation goes through the list's own allocator (the `alloc` field the
   other helpers use), never `malloc` directly. Releasing (list-drop, Q1229, just landed on dev) must still free the grown
   buffer: check one `run/` case under the debug ownership checker.
3. Spec: add both to the `List<T>` member list where `append`/`copy` are documented, one line each. CHANGELOG
   `## [Unreleased]` line.
4. Tests: `run/` cases for appendAll (empty span, empty list, plain ints, strings or a struct owning a list, self-append),
   for reserve (then appends do not move `ptr`: observe through a test that compares a span's pointer if such a probe
   exists; otherwise capacity via any existing introspection; otherwise only behaviour), negative reserve panic, and a
   `diag/` case for wrong argument types. Run only touched selectors: `bayan test tests/cases --only 'run/list-append-all'`
   etc., plus `src/semantics` and `src/emitter` test blocks you touch (`bayan test --package src src/emitter --only "<name>"`).
   Do not run the full suite. Break-check: make `appendAll` copy one element fewer (change the file's length), see a test
   fail, restore with `git checkout --`.
5. Measure: 100 MB of `u8` appended in 64 KB spans, `append` loop vs `appendAll`, `bayan build` default mode; report both.
6. Commits: source first, then test inputs, then expected outputs naming the source sha, docs separately. Do not regenerate
   `bootstrap/bayan.c` and do not touch `tests/cases/FREEZE.tsv` by hand. Conventional prefixes, no AI attribution. Push.

## Report (last message)
The change, the `reserve` semantics picked, self-append handling, test results with counts, break-check result, the two
timings, anything left open (sabk, other collection types).
