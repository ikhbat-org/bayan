# 033 — Plan
Spec: ./033-spec.md
Status: draft
Release: unscheduled (0.6.0 per `docs/roadmap/0.6.md`; `VERSION` is still 0.5.11-dev)
Sources: `./033-spec.md`; `docs/roadmap/0.6.md`; `docs/plans/2026-12-13-034-string-frees.md`; `docs/plans/2026-12-18-058-leak-free-plan.md`; `docs/specs/038-diagnostic-codes/038-spec.md`; owner plan decisions 2027-01-02
Tasks: ./033-tasks.md

Every path and line number below was read on `feat/0.6.0-owned-text` at `7ff537007b` (2027-01-02). Re-check a line
before editing it.

## Scope of 0.6.0

0.6.0 adds the owned type beside today's `string` and changes nothing a 0.5.x program can observe. The bar is the
roadmap's: `Text` frees deterministically, the new `run/` cases are LSan clean, and the 58,434 rows of
`tests/cases/FREEZE.tsv` stay as they are.

| Requirement | 0.6.0 | Later |
|---|---|---|
| R1 `string` is the borrowed view | unchanged type; no new rule on `string` | producers that allocate stop returning `string` with R5 |
| R2 `Text` owns, moves, is disposed once | yes | |
| R3 `Text` accepted where `string` is expected | yes | |
| R4 no implicit `string` to `Text` | yes | |
| R5 allocating operations yield `Text` | only `Text(x)`, `s.copy()` where a `Text` is expected, and `t.copy()` on a `Text` | every other producer, with R10; release not named in the roadmap (question 1) |
| R6 read parity | yes | |
| R7 `==`, `<=>` across both | yes | |
| R8 borrowed text where owned is required | yes, BYN2308 | |
| R9 `diag/` and `run/` cases | for everything in this column | one `run/` case per R5 producer, with R5 |
| R10 `bayan fix` migration | no | with R5 |
| R11 debug double free, use after move | yes, through the existing ownership checker | |
| R12 spec, book, reference | `docs/memory-leaks.md`, changelog fragment, spec 033 status | §3.2, §9.3, §9.4, §16.4, book, reference, with R5 |
| `Map<string, _>` computed keys, `StrBuf` frees | no | 0.6.1 (roadmap) |

Plan 034's companion release for plain `string` locals, Q1400's fresh-text releases and `ldTextListReleaseHelper`
(`src/emitter/cprint/drop.byn:55`) are not touched: they go when R5 lands.

## Settled decisions

1. **No `.view` member.** A `Text` borrows as `string` through an implicit conversion (R3). `view` is already a
   `StrBuf` member (`src/semantics/builtins.byn:2877`); none is added to `Text`.
2. **No `Text` literal.** A literal is a `string`; `Text("x")` or `"x".copy()` where a `Text` is expected owns one.
3. **Staging** as in the table above.
4. **`Text` is a `BuiltinKind`, not a `PrimitiveKind`.** `isString` (`src/semantics/types.byn:451`) stays
   `t == prim(.string)`, so none of its 127 uses in `builtins.byn` nor any other changes meaning for existing programs.
5. **`s.copy()` is target-typed in 0.6.0.** With a `string` receiver it yields `Text` only where the expected type is
   `Text` (a typed local, field, parameter, return or element); elsewhere it yields `string` as in 0.5.x, so
   `let t = s.copy()` keeps its 0.5.x meaning. `copy(to: arena)` never yields `Text` in 0.6.0.
6. **A `Text` carries its allocator**, as a `List` does, so its release never consults `byn_context` (plan 034,
   Neon HIGH2). Cost: 24 bytes instead of 16.

## Contract between the slices

These names are fixed here so the four slices can be written against them at the same time. Task T0 adds the enum
cases and nothing else.

| Layer | Name | Where | Meaning |
|---|---|---|---|
| semantics | `BuiltinKind.text` | `src/semantics/types.byn:114`, appended after `mappedFile`; `builtinKindOf` gets `case 32` (`:240`) | the type; displays as `Text` (`:1057` switch) |
| semantics | `BuiltinFunction.textNew` | `src/semantics/symbols.byn:60`, appended | `Text(x)`, one `string` parameter `text` |
| semantics | `BuiltinMember.stringCopyText` | enum holding `stringCopy` (`src/semantics/bound.byn:109`), appended | `s.copy()` where a `Text` is expected |
| semantics | `BuiltinMember.textCopy` | same enum, appended | `t.copy()` on a `Text` |
| semantics | `ConversionKind.textToString` | `src/semantics/bound.byn:247`, appended | the R3 borrow |
| semantics | `semantics.isText(Type)` | `src/semantics/types.byn`, beside `isString` | `t == builtinType(.text)` |
| runtime | `byn_text` | `runtime/bayan-rt.h`, after `byn_str` (`:40-43`) | `{ const uint8_t* ptr; int64_t len; byn_alloc* alloc; }`; the zero value is the empty text |
| runtime | `byn_text byn_text_copy(byn_str s, byn_alloc* to)` | declared beside `byn_str_copy` (`bayan-rt.h:462`), defined in `bayan-rt.c` | allocates `s.len` bytes from `to`; `s.len == 0` allocates nothing and returns `{NULL, 0, to}` |
| runtime | `static inline byn_str byn_text_str(byn_text t)` | `bayan-rt.h` | `(byn_str){t.ptr, t.len}` |
| runtime | `static inline void byn_text_release(byn_text* t)` | `bayan-rt.h`, beside `byn_str_release` (`:749`) | `byn_own_release(t->ptr)` under `BYN_DEBUG`, `byn_release(t->alloc, ptr)` when `ptr` is set, then `*t = (byn_text){0}` |
| emitter | C type `byn_text`, key `text` | `src/emitter/cprint/common.byn:60`, `:141` | |

Appending keeps every existing ordinal, as plan 034 did for `BYN_WRITE_TEMP`.

## Design

### Runtime (slice A)

- The four items of the contract, and nothing else. `byn_text_release` frees through the text's own allocator;
  `byn_release` frees only `General` blocks (plan 034), so a `Text` made under an arena is released by the arena.
- R11 uses the checker that exists: `byn_own_claim`, `byn_own_read`, `byn_own_release`, `byn_own_drop`
  (`bayan-rt.h:175-185`), whose panics are §9.3's `second owner of <T>: owned since f:l` and
  `use of moved <T>: moved at f:l` (`docs/bayan-spec.md:1570`). No new panic text. A release clears the value, so a
  second release of one place does nothing; a double free can only come from two owners, which the checker reports.
- `BYN_RUNTIME_VERSION` (`bayan-rt.h:10`, now 42) takes the number `scripts/agents/alloc-id.sh rt` prints, with its
  row in `runtime/tests/runtime-version.c`.
- The runtime text lives three times: `runtime/`, `bootstrap/` (synced by `scripts/dev.sh regen-bootstrap`) and the
  embedded copy in `src/driver/runtime.byn`. How the embedded copy is refreshed was not found in `scripts/dev.sh`;
  slice A finds the step earlier runtime changes used before editing it by hand (gap 1).
- C test `runtime/tests/text-owned.c`, modelled on `runtime/tests/owned-box.c` and registered in
  `runtime/tests/run.sh` with a `check text-owned "…"` line (as `:895`).

### Semantics (slice B)

- **Name.** `Text` joins the built-in names in `resolveCoreType` (`src/semantics/typeresolve.byn:511`), in the group
  that a user or imported type of the same name comes before (`:652-659`, the `CancelSource` group), and in
  `suggestType`'s list (`:1552`). `std.text` declares `public struct Text` (`src/semantics/stdsource.byn:7153`,
  `lib/std/text`), so a file that imports it keeps that meaning of `Text` and writes `core.Text` for the owned type
  (`typeresolve.byn:419`, Q1313). `Text` is not added to `t11IsCoreTypeName` (`src/semantics/compile.byn:3985`) in
  0.6.0: BYN2912 would then fire on `std.text`. See question 2.
- **Construction.** `Text(x)` is registered in `t9Create` with `t9Make(for: "Text", as: .textNew,
  to: builtinType(.text), from: t9One("text", as: prim(.string)), at: "Text")` (as `Arena` at
  `src/semantics/builtins.byn:198-206`) and added to the names `express.byn:2038-2056` resolves as type references.
  In a file where `Text` is the `std.text` struct, `Text(x)` keeps failing as it does today.
- **`copy`.** In `method` (`builtins.byn:2441`): a `Text` receiver gets `copy` as `.textCopy` returning `Text` with no
  parameter; every other member name is looked up on `prim(.string)`. For a `string` receiver the binder swaps
  `.stringCopy` for `.stringCopyText` when the expected type is `Text` and no `to:` is written, the way it already
  picks `StringPartsRune` (`:2548`).
- **R3, R6, R7.** `implicit` (`src/semantics/conversions.byn:11`) returns `.textToString` for `isText(a) &&
  isString(t)`, with or without `argument`, and the optional lift at `:24` accepts it. That covers arguments,
  initializers, assignments and returns. Where the binder asks `isString` of an operand instead of converting (member
  receivers, both sides of a binary operator, interpolation holes, `switch` subjects, indexing and slicing), a
  `Text`-typed operand is first wrapped in that conversion by one helper, `t33Borrowed(ref c, for: BExpr) → BExpr`.
  The sites are the `isString(` and `prim(.string)` uses in `express.byn`, `express2.byn`, `express3.byn` (6 each),
  `calls.byn` (3), `calls2.byn` (6), `binder.byn` (3); each is read, not assumed (gap 2). `common`
  (`conversions.byn:210`) then gives `string` for `Text` with `string`, and the helper covers `Text` with `Text`.
- **R4, R8.** `string` to `Text` has no conversion. Where a `Text` is expected and a `string` is found, the binder
  reports **BYN2308** instead of BYN2300, with a fix that appends `.copy()`.
- **R2.** `.text` joins `isUniqueHandle` (`conversions.byn:244`) and `t9IsUnique` (`builtins.byn:2676`, which shares
  the list). An implicit copy is then BYN3223, a read after a move BYN3203, a copy of a `List<Text>` BYN3224, with no
  new code. `ownership.byn:934` already suggests `.copy()` for it. The producer lists gain the new builtins:
  `ownership.byn:1595` and `:1657`, `region.byn:2000` and `:2011`, `region2.byn:695`, and `effects.byn` wherever
  `.stringCopy` and `.strBufGrow` are listed (`uses alloc`).
- **Region of the borrow.** `.textToString` is a view of its operand, as `.listToSpan` is: `region.byn:1514`,
  `region2.byn:1247`, `:1344`, `:3681`. A view that outlives its `Text` is then BYN3303, BYN3305 or BYN3306, and a
  `Text` assigned over or moved while viewed is BYN3323 or BYN3324, as for a `List` and its `Span`. `hasRoom`
  (`region2.byn:736`) and `isBorrow` (`types.byn:486`) already answer no for an unlisted builtin, which is right: a
  `Text` holds no view.
- **A view of a temporary.** `.listToSpan` exists only in argument position; `.textToString` does not. The emitter
  releases an owning rvalue at the end of its statement (plan 058 task 4), so `let string s = Text("a")` would read
  freed memory. A `.textToString` whose operand is not a place, outside an argument, an operator operand, a receiver
  or a hole, is **BYN3308**.
- **Refused by rules that exist.** A `Text` map key (`isKeyType`, `types.byn:776`: `Text` is not in it), a `Text` at
  the C boundary, and whatever `isSendable` (`sendable.byn:43`) says for an unlisted builtin. Slice B reads each and
  changes none; slice D pins each with a `diag/` case under the code the compiler prints.

### Diagnostics

Both numbers are absent from `src/semantics/codes.byn`, `docs/diagnostics-allocated.txt`, `038-map.tsv`,
`038-skip.txt`, `docs/DIAGNOSTICS.md` and `<git-common-dir>/bayan-id-reservations` (checked 2027-01-02). They are
taken with `alloc-id.sh`, and the number it prints wins if it differs.

| Code | Case name | Group | Severity | Message | Help |
|---|---|---|---|---|---|
| BYN2308 | `textNeedsCopy` | 230 mismatch | error | "expected `Text`, found `string`: a `string` borrows its text" | "write `{0}.copy()` to own a copy" (fix: append `.copy()`) |
| BYN3308 | `textViewOfTemporary` | 330 borrows that escape | error | "this `string` borrows a `Text` that is dropped at the end of the statement" | "bind the `Text` to a local first, or declare `{0}` as `Text`" |

Reused as they are: BYN3203 `useAfterMove`, BYN3204 `cannotMove`, BYN3223 `implicitCopy`, BYN3224
`copyUniqueElement`, BYN3303 `borrowField`, BYN3305 `borrowOutlivesSource`, BYN3306 `borrowReturned`, BYN3323
`modifiedWhileBorrowed`, BYN3324 `movedWhileBorrowed`.

### Emitter (slice C)

`Text` enters the one drop table and gets the rest from it.

- `src/emitter/ltree/ltree.byn`: `isText` beside `isStrBuf` (`:58`); `ownsHeap` (`:73`) and `verifyOwns` (`:119`)
  add `|| isText(type)`. `dropsHandle` is unchanged, so `t81Droppable` is false and `ldReleases`
  (`src/emitter/lowerdrop.byn:60`) is true for a `Text` local. Scope exit on every path, `move`, `return`, a field, a
  list element, an optional, a tuple item and assignment over a place (`ldBeforeAssign`, `lowerdrop.byn:394`) then
  free it through the existing `.releaseLocal` and `.release` paths.
- `src/emitter/cprint/drop.byn:218` `ldReleaseHelper`: `return "byn_text_release"` for `Text`, beside the `string`
  line at `:221`.
- `src/emitter/cprint/common.byn`: C type (`:60`), key (`:141`), and `zeroInit` (`:343`) if a builtin needs a case.
- `src/emitter/cprint/own.byn`: `.text` in `ownsStorage` (`:19`) and `handsOverStorage` (`:43`), and the claimed
  storage expression at `:149` is `.ptr`. This is all of R11 on the emitter side.
- `src/emitter/cprint/builtin.byn`: `.textToString` prints `byn_text_str(v)` beside `.listToSpan` (`:891`);
  `.stringCopyText` prints `byn_text_copy(recv, byn_context)` beside `.stringCopy` (`:69`); `.textCopy` prints
  `byn_text_copy(byn_text_str(recv), byn_context)`. `src/emitter/cprint/expr.byn`: `.textNew` prints
  `byn_text_copy(arg, byn_context)` beside `.strBufNew` (`:554`).
- `src/emitter/lowerexpr.byn:275`: `.textToString` joins `.listToSpan` and `.stringToBytes`, so an operand that is
  not repeatable is spilled and its temporary is released at the end of the statement.
- `src/emitter/lowerdrop.byn`: `.textNew`, `.stringCopyText` and `.textCopy` join `ldFreshBuiltin` (`:1226`) and
  `ldFreshMember` (`:1244`), so a result never bound has a statement owner. `Text` is not added to the exemption
  list of `ldVerifyGap` (`:3002`).

### Tests and docs (slice D)

- `tests/cases/diag/text-*.byn` with `.diag`, `tests/cases/run/text-*.byn` with `.stdout` (`// mode: debug` where a
  panic is expected), and `tests/cases/run/leak-shape-text-*.byn`, which the leak-shape gate picks up by name
  (`scripts/hardening/sanitize.sh --leak-shapes`). No row is added to `scripts/hardening/leak-shape-gaps.tsv` or
  `scripts/hardening/lsan-ratchet.tsv`.
- A bound in `src/driver/bounds.byn` beside "bound: string-frees" (`:340`) for the spec's first acceptance
  criterion.
- Expected files come from the run (`BAYAN_UPDATE=1`), never typed by hand, and land in a commit separate from
  source (`golden-commit-check.sh`).

## Verification

Nothing heavy runs on `mb1`. Suites, golden runs, bounds and sanitizers run on `wp1` (Debian WSL) or `bayan-test01`
under `systemd-run --user --scope -q -p MemoryMax=12G`. The per-slice commands are in `./033-tasks.md`. The
release-level checks:

1. Zero regressions: `git diff --stat <base> -- tests/cases` lists only new `text-*` and `leak-shape-text-*` files;
   `scripts/ci/freeze-check.sh HEAD` passes; `bash scripts/test.sh --jobs 8` is green.
2. Exactly once (L-a): `scripts/hardening/sanitize.sh --leak-shapes --also <file listing the new run/text-* cases>`
   exits 0 with no new ratchet or gap row.
3. Read parity (L-c): `run/text-read-parity` prints the same line for each R6 operation on a `string` and on a
   `Text` of the same bytes.
4. Bootstrap: `scripts/dev.sh regen-bootstrap`, then `scripts/ci/bootstrap-check.sh`, as the last commit.

## Break-tests

Each is run once, its failing output recorded in the landing note, and reverted.

1. `byn_text_release` without the `byn_release` call: `run/leak-shape-text-reassign` must leak and the bound must fail.
2. `ownsHeap` without `isText`: the same case must leak.
3. `.textToString` removed from `region.byn:1514`: `diag/text-view-escapes` must lose its diagnostics.
4. The BYN3308 check removed: `diag/text-view-of-temporary` must fail, and the same source run under ASan must
   report a use after free.
5. `.text` removed from `isUniqueHandle`: `diag/text-copy-move` must fail.

## Risks

- **A view outlives its `Text`.** The borrow rides on the `.listToSpan` region rules; a site that treats a
  conversion as opaque frees text still in use. Mitigation: break-tests 3 and 4, ASan over every new `run/` case.
- **A hidden `isString` site.** A `Text` operand reaching code that tests `isString` without the helper reports a
  wrong BYN2300. Mitigation: `run/text-read-parity` lists every R6 member of `builtins.byn:2465-2557` and every
  `string` property, so a missed site fails to compile.
- **Two meanings of `Text`.** See question 2. Mitigation in 0.6.0: the imported struct wins, `core.Text` is the way out.
- **Unique handle side effects.** `holdsUniqueHandle` (`conversions.byn:262`) now sees `Text`, so BYN3206 and the
  channel rules apply to values holding one. Intended, and pinned by a `diag/` case.
- **Arena contexts.** A `Text` copied under `provide` of an arena must not outlive it. `region2.byn:695` makes its
  result borrow the context as a `StrBuf()` does; `run/text-arena` and a `diag/` case cover it.

## Gaps and questions

Gaps are for the slice that meets them to close by reading; questions need the owner.

- Gap 1: the step that refreshes the runtime copy in `src/driver/runtime.byn`.
- Gap 2: the exact binder functions behind the `isString` counts above; only the files and counts were read.
- Gap 3: whether `src/driver/diagdocs.byn` (the `doc1025` constants) is generated by
  `scripts/docs/gen-diagnostics.sh` or edited by hand.
- Question 1: which 0.6.x release carries R5, R10 and R12. `docs/roadmap/0.6.md` names none.
- Question 2: the long-term name clash between the owned `Text` and `std.text`'s `Text`. Options: (a) keep 0.6.0's
  rule (the imported struct wins, `core.Text` for the owned type); (b) rename the `std.text` struct with a
  `bayan fix` rule and a `28xx` old-spelling error; (c) make the `std.text` functions statics of the built-in type.
  Recommendation: (b), with R10, because (a) makes owned text awkward in the files that do the most text work.
