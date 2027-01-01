# 033 — Tasks
Plan: ./033-plan.md
Status: draft
Release: unscheduled (0.6.0 per `docs/roadmap/0.6.md`)
Sources: `./033-spec.md`; `./033-plan.md`

Branch `feat/0.6.0-owned-text`. T0 lands first; slices A to D then run at the same time, each on its own files, and
T9 joins them. Source, test inputs, expected files, docs and the bootstrap regen are separate commits. Nothing heavy
runs on `mb1`: suites, golden runs, bounds and sanitizers go to `wp1` or `bayan-test01` under
`systemd-run --user --scope -q -p MemoryMax=12G`. Stage 1 for every command below:
`bash scripts/bootstrap-build.sh --out tmp/w`, then `BAYAN_EXE=tmp/w/bayan-stage1`.

A slice edits only the files in its row. A change it needs elsewhere goes to that file's slice as a note.

| Slice | Owns |
|---|---|
| T0 | the five enum cases and `isText` (listed in T0) |
| A | `runtime/bayan-rt.h`, `runtime/bayan-rt.c`, `runtime/tests/text-owned.c`, `runtime/tests/run.sh`, `runtime/tests/runtime-version.c`, `src/driver/runtime.byn` |
| B | `src/semantics/*.byn` (not `stdsource.byn`), `docs/diagnostics/BYN2308.md`, `docs/diagnostics/BYN3308.md`, `docs/diagnostics-allocated.txt`, `docs/DIAGNOSTICS.md` |
| C | `src/emitter/**` |
| D | `tests/cases/diag/text-*`, `tests/cases/run/text-*`, `tests/cases/run/leak-shape-text-*`, `src/driver/bounds.byn`, `docs/memory-leaks.md`, `changelog.d/`, `docs/specs/033-owned-text/033-spec.md` (status line) |
| T9 | `bootstrap/`, `tests/cases/FREEZE.tsv`, `tests/cases/emit/run-c.sha256`, expected files |

## T0 — Contract (serial, before the slices)
- [ ] T0.1 Add the names of the plan's contract table with no behaviour: `BuiltinKind.text` and `builtinKindOf`
  `case 32`, the `Text` display case, `isText` (`src/semantics/types.byn:114`, `:240`, `:451`, `:1057`);
  `BuiltinFunction.textNew` (`src/semantics/symbols.byn:60`); `BuiltinMember.stringCopyText` and `.textCopy` (the
  enum at `src/semantics/bound.byn:109`); `ConversionKind.textToString` (`bound.byn:247`). Each is appended last.
  Where a `switch` over one of these enums has no `default`, add the case with the neutral result its neighbours
  give — covers: R2 — done when: `bayan check src/driver` passes, `bayan test tests/cases --only 'emit-c/'` on `wp1`
  shows no changed expected file, and no program can yet write `Text`.

## Slice A — Runtime C ABI, alloc, drop, debug checks, C tests
- [ ] A1 `byn_text`, `byn_text_str`, `byn_text_release` in `runtime/bayan-rt.h` (after `byn_str` at `:40-43`, and
  beside `byn_str_release` at `:749`); `byn_text_copy` declared beside `byn_str_copy` (`:462`) and defined in
  `runtime/bayan-rt.c` beside it. Text exactly as the plan's contract table — covers: R2 — done when:
  `cc -std=c11 -fsyntax-only -DBYN_DEBUG -I runtime runtime/bayan-rt.c` and the same without `-DBYN_DEBUG` are clean.
- [ ] A2 `BYN_RUNTIME_VERSION`: take the number from `scripts/agents/alloc-id.sh rt --for "spec 033 Text"`, set it
  at `runtime/bayan-rt.h:10`, add its row to `runtime/tests/runtime-version.c` — covers: R2 — done when: the
  `runtime-version` line of `runtime/tests/run.sh` passes.
- [ ] A3 `runtime/tests/text-owned.c`, modelled on `runtime/tests/owned-box.c`, with a counting allocator. It
  checks: a copy holds the bytes and the allocator it was given; `byn_text_str` returns the same pointer and length;
  a release calls the allocator's free once and leaves `{NULL, 0, NULL}`; a second release calls it zero more times;
  an empty source allocates nothing; a text made under an arena is not passed to the general free; a release made
  while `byn_context` is another allocator still frees through the text's own — covers: R2, L-a — done when: it
  prints its expected lines under `check text-owned "…"` in `runtime/tests/run.sh` (placed after `owned-box`, `:895`).
- [ ] A4 Debug checks in the same C file, built with `-DBYN_DEBUG` (run.sh's `build` already passes it): after
  `byn_own_claim` of a text's block, a second `byn_own_claim` from another place panics with
  `second owner of Text: owned since …`; `byn_own_read` of a moved slot panics with `use of moved Text: moved at …`;
  after `byn_text_release` the block has no record, so a new block at the same address is claimed without a panic.
  Catch the panics the way the existing own-table tests do (`runtime/tests/own-table-threads.c`, `rt-internal.c`);
  if neither shows how, stop and report — covers: R11 — done when: the three lines are in the expected output.
- [ ] A5 Refresh the embedded runtime in `src/driver/runtime.byn` by the step earlier runtime changes used (plan
  gap 1). Do not touch `bootstrap/` (T9) — covers: R2 — done when: the runtime text and the embedded copy are
  identical by the repo's own check, and `runtime/libc-uses.txt` needs no change.
- Verify slice A (`wp1`): `bash scripts/test.sh --only runtime`; `CC="cc -fsanitize=address,undefined" bash
  runtime/tests/run.sh 2>&1 | grep -E 'text-owned|runtime-version'`.
- Commit: `feat(runtime): byn_text, its copy and release (spec 033)`.

## Slice B — Semantics: type, builtins, ownership, region, diagnostics
- [ ] B1 The name: `Text` in `resolveCoreType` (`src/semantics/typeresolve.byn:511`), in the group a user or
  imported type comes before (`:652-659`), and in `suggestType` (`:1552`). Not in `t11IsCoreTypeName`
  (`src/semantics/compile.byn:3985`) — covers: R2 — done when: `Text` resolves to `builtinType(.text)` in a file
  without `import std.text`, to the `std.text` struct in one with it, and `core.Text` to the built-in in both; the
  `std.text` cases of `tests/cases` are unchanged.
- [ ] B2 `Text(x)`: `t9Make(… for: "Text", as: .textNew, to: builtinType(.text), from: t9One("text", as:
  prim(.string)), at: "Text")` in `t9Create` (`src/semantics/builtins.byn:152`, beside `Arena` at `:198`), and
  `Text` in the name list at `src/semantics/express.byn:2038` — covers: R4, R5 — done when: `let t = Text("a")` binds
  with type `Text` and `uses alloc`.
- [ ] B3 `copy`: in `method` (`builtins.byn:2441`) a `Text` receiver gets `copy` as `.textCopy` returning `Text`,
  no parameter; any other name is looked up on `prim(.string)`. The binder swaps `.stringCopy` for
  `.stringCopyText` when the expected type is `Text` and no `to:` is written — covers: R4, R5 (staged) — done when:
  `var Text t = "a".copy()` and `let Text u = t.copy()` bind, `let s = "a".copy()` is still `string`, and
  `let Text v = "a".copy(to: arena)` is BYN2308.
- [ ] B4 The borrow: `implicit` (`src/semantics/conversions.byn:11`) returns `.textToString` for
  `isText(a) && isString(t)` whatever `argument` is, and the lift at `:24` accepts it. Helper
  `t33Borrowed(ref c, for: BExpr) → BExpr` wraps a `Text`-typed operand, called at member receivers, both binary
  operands, interpolation holes, `switch` subjects, indexing and slicing (the `isString` sites of `express.byn`,
  `express2.byn`, `express3.byn`, `calls.byn`, `calls2.byn`, `binder.byn`; read each, plan gap 2) — covers: R3, R6,
  R7 — done when: every member of `builtins.byn:2465-2557`, `length`, `runes`, `bytes`, `lines`, a slice, `==`,
  `!=`, `<`, `<=>` and a hole bind on a `Text` with the result type they have on a `string`, for `Text` with
  `string` in both orders and `Text` with `Text`.
- [ ] B5 Ownership: `.text` in `isUniqueHandle` (`conversions.byn:244`) and `t9IsUnique` (`builtins.byn:2676`);
  the `why` sentence of `t6Find` (`conversions.byn:333`) reads well for `Text`; `.textNew`, `.stringCopyText`,
  `.textCopy` join the producer lists at `src/semantics/ownership.byn:1595` and `:1657`, and `effects.byn` wherever
  `.stringCopy` and `.strBufGrow` are listed — covers: R2 — done when: a second use of a `Text` local is BYN3223
  with the `.copy()` help of `ownership.byn:934`, a read after `move` is BYN3203, and `List<Text>.copy()` is BYN3224.
- [ ] B6 Region: `.textToString` beside `.listToSpan` at `src/semantics/region.byn:1514`,
  `src/semantics/region2.byn:1247`, `:1344`, `:3681`; the new producers at `region.byn:2000`, `:2011` and
  `region2.byn:695` — covers: R3 — done when: a view stored in a longer-lived `string` field is BYN3303 or BYN3305,
  a view returned is BYN3306, a `Text` assigned over while viewed is BYN3323, moved while viewed is BYN3324, and a
  `Text` copied under `provide` of an arena cannot leave the arena's scope.
- [ ] B7 BYN2308 `textNeedsCopy`: `scripts/agents/alloc-id.sh diag --group 230 --for "spec 033 textNeedsCopy"`
  (use the number it prints). In `src/semantics/codes.byn`: the case (beside `:413`), the code (`:483` table), the
  message (`:890` table), `allSemaCodes`. Reported where a `Text` is expected and a `string` is found, in place of
  BYN2300, with `hasFix`, `fixSpan` the expression and `fixReplacement` the expression plus `.copy()` (the shape of
  `typeresolve.byn:621-631`). Page `docs/diagnostics/BYN2308.md`; `docs/DIAGNOSTICS.md` and
  `docs/diagnostics-allocated.txt` through `scripts/docs/gen-diagnostics.sh`; `src/driver/diagdocs.byn` only if that
  script writes it (plan gap 3; if it is hand-edited, hand the page text to the lead) — covers: R4, R8, R9 — done
  when: a `Text` field assigned `line.trimmed()` reports BYN2308 naming `.copy()`, and `bayan fix` applies it.
- [ ] B8 BYN3308 `textViewOfTemporary`: `alloc-id.sh diag --group 330 --for "spec 033 textViewOfTemporary"`. Same
  four places in `codes.byn`, page `docs/diagnostics/BYN3308.md`. Reported for a `.textToString` whose operand is
  not a place, outside an argument, an operator operand, a receiver or a hole — covers: R3, R9 — done when:
  `let string s = Text("a")`, `s = Text("a")` and `return Text("a")` from a `string` function report it, and
  `print(Text("a"))`, `Text("a").length` and `Text("a") == "a"` do not.
- [ ] B9 Read, do not change: `isKeyType` (`src/semantics/types.byn:776`), the C-boundary type check, `isSendable`
  (`src/semantics/sendable.byn:43`). Tell slice D the code each prints for a `Text` — covers: R9 — done when: the
  three codes are written in the slice's hand-off note, or a wrong acceptance is reported as a blocker.
- [ ] B10 Unit tests beside the existing ones: `src/semantics/types-t29.test.byn` (kind, display, `isText`),
  `src/semantics/conversions-t29.test.byn` (`implicit` both ways), `src/semantics/builtins-t29.test.byn` (`method`
  on a `Text`) — covers: R2, R3, R4, R6 — done when: the three test files pass.
- Verify slice B (`wp1`): `"$BAYAN_EXE" test src/semantics`; `"$BAYAN_EXE" check src/driver`;
  `"$BAYAN_EXE" test tests/cases --only 'diag/'` and `--only 'sem/'` with no changed expected file;
  `bash scripts/ci/diagnostic-codes.test.sh`; `bash scripts/docs/check.sh`.
- Commit: `feat(semantics): owned Text, its borrow as string, BYN2308, BYN3308 (spec 033)`.

## Slice C — C emitter: type, conversions, drop, reassignment, interop
- [ ] C1 The C type: `byn_text` at `src/emitter/cprint/common.byn:60`, key `text` at `:141`, and a `zeroInit`
  case (`:343`) if builtins need one — covers: R2 — done when: a `Text` local, field, list element and optional
  print as `byn_text` and start zeroed.
- [ ] C2 The drop table: `isText` beside `isStrBuf` (`src/emitter/ltree/ltree.byn:58`), `|| isText(type)` in
  `ownsHeap` (`:73`) and `verifyOwns` (`:119`); `return "byn_text_release"` in `ldReleaseHelper`
  (`src/emitter/cprint/drop.byn:218`, beside `:221`). `dropsHandle` unchanged — covers: R2, L-a — done when: the
  emitted C of a function with a `Text` local holds one `byn_text_release(&t)` on each exit (fall-through, `return`,
  `break`, `continue`, a failure), one before the store of `t = Text("b")` (`ldBeforeAssign`,
  `src/emitter/lowerdrop.byn:394`), none after `move t`, and a `bynh_rel_*` helper of a struct, `List<Text>`,
  `Text?` and tuple calls it per part.
- [ ] C3 Producers: `.textNew` prints `byn_text_copy(arg, byn_context)` beside `.strBufNew`
  (`src/emitter/cprint/expr.byn:554`); `.stringCopyText` prints `byn_text_copy(recv, byn_context)` beside
  `.stringCopy` (`src/emitter/cprint/builtin.byn:69`); `.textCopy` prints
  `byn_text_copy(byn_text_str(recv), byn_context)`. All three join `ldFreshBuiltin` (`lowerdrop.byn:1226`) and
  `ldFreshMember` (`:1244`) — covers: R4, R5 (staged) — done when: `print(Text("a"))` emits a temporary released at
  the end of its statement, also in a loop condition and a `switch` subject.
- [ ] C4 The borrow: `.textToString` prints `byn_text_str(v)` beside `.listToSpan`
  (`src/emitter/cprint/builtin.byn:891`), and joins the spill test at `src/emitter/lowerexpr.byn:275` — covers: R3,
  R6, R7 — done when: `greet(t)`, `t.length`, `t == "a"`, `$"{t}"` and `for r in t.runes` emit no allocation and no
  release of `t`.
- [ ] C5 Debug ownership: `.text` in `ownsStorage` (`src/emitter/cprint/own.byn:19`) and `handsOverStorage`
  (`:43`); the claimed storage at `:149` is the text's `.ptr` — covers: R11 — done when: a debug build of a program
  that reads a moved `Text` through an `unsafe` alias panics with `use of moved Text: moved at …`. If no safe
  program can reach either panic, say so to slice D, which then covers R11 by the C test alone.
- [ ] C6 The verifier: `Text` stays off the exemption list of `ldVerifyGap` (`lowerdrop.byn:3002`) — covers: L-a —
  done when: `BAYAN_VERIFY_OWNERSHIP=1` over slice D's `run/text-*` inputs reports no unowned `Text` rvalue.
- [ ] C7 Emitter unit tests beside `src/emitter/lowerexpr-t29.test.byn:1040` (the `byn_str_release(&t0)` case):
  one each for scope exit, reassignment, `move`, a statement temporary — covers: R2 — done when: they pass.
- Verify slice C (`wp1`): `"$BAYAN_EXE" test src/emitter`; `"$BAYAN_EXE" test tests/cases --only 'emit-c/'` with
  no changed expected file; `"$BAYAN_EXE" build --emit-c` of each `tests/cases/run/text-*.byn` and a read of the C
  for C2's counts.
- Commit: `feat(emitter): Text storage, borrow and release through the drop table (spec 033)`.

## Slice D — diag/, run/, LSan cases, bound, docs
Inputs are written while A to C are in progress, against the plan. Expected files are made at T9 by the run.

- [ ] D1 `tests/cases/diag/text-needs-copy.byn`: BYN2308 on a `Text` field from `line.trimmed()` (the spec's third
  acceptance criterion), a `Text` local from a literal, a `Text` argument from a `string`, a `Text` return, a
  `List<Text>.append` of a `string`, `copy(to: arena)`. Negatives: `.copy()` and `Text(…)` in each place — covers:
  R4, R8, R9.
- [ ] D2 `tests/cases/diag/text-view-of-temporary.byn`: BYN3308 positives and negatives of B8 — covers: R3, R9.
- [ ] D3 `tests/cases/diag/text-view-escapes.byn`: BYN3303 or BYN3305 (view into a longer-lived field), BYN3306
  (view returned), BYN3323 (assigned over while viewed), BYN3324 (moved while viewed), a `Text` leaving its arena
  — covers: R3, R9.
- [ ] D4 `tests/cases/diag/text-copy-move.byn`: BYN3223 (second use), BYN3203 (read after `move`), BYN3224
  (`List<Text>.copy()`) — covers: R2, R9.
- [ ] D5 `tests/cases/diag/text-not-allowed.byn`: `Map<Text, i64>`, a `Text` in an `extern` signature, a `Text`
  sent on a channel, each with the code slice B reports in B9; and `tests/cases/diag/text-std-text-name.byn`: with
  `import std.text`, `Text.graphemes(s)` compiles, `core.Text` is the owned type, `Text("a")` is today's error
  — covers: R9.
- [ ] D6 `tests/cases/run/text-borrow.byn`: `void greet(string name)` called with a literal, a slice and a `Text`
  (second acceptance criterion); a `Text` passed to `print`, used in a hole, as a `switch` subject, in
  `for r in t.runes`, as `string?` — covers: R3, R9.
- [ ] D7 `tests/cases/run/text-read-parity.byn`: for each member of `builtins.byn:2465-2557` and `length`, `runes`,
  `bytes`, `lines`, slicing, `==`, `!=`, `<`, `<=>`, one line printing the result on a `string` and on a `Text` of
  the same bytes, including empty text and non-ASCII text; `Text` with `string` in both orders and `Text` with
  `Text` — covers: R6, R7, L-c.
- [ ] D8 `tests/cases/run/leak-shape-text-reassign.byn` (`// mode: debug`): 10,000 reassignments of
  `var Text t = "a".copy()` in a loop; a `Text` field of a struct replaced in a loop through `ref this` (plan 034's
  incident shape); a `Text` declared in a loop body — covers: R2, L-a.
- [ ] D9 `tests/cases/run/leak-shape-text-exits.byn`: a `Text` local left by fall-through, `return`, `break`,
  `continue`, a `fail` caught by the caller, and a `defer`; a `Text` returned and received; `Text("a")` never bound
  — covers: R2, L-a.
- [ ] D10 `tests/cases/run/leak-shape-text-places.byn`: `move` into a field, a `List<Text>` (append, overwrite
  `xs[i] = …`, `clear`, drop), a `Map<i64, Text>` value (overwrite, `remove`, drop), a `Text?` set to `null`, a
  tuple item, a union payload — covers: R2, L-a.
- [ ] D11 `tests/cases/run/text-arena.byn`: the D8 loop under `provide` of an arena, and a `Text` made under
  `General`, released while an arena is the context — covers: R2.
- [ ] D12 `tests/cases/run/text-debug-moved.byn` (`// mode: debug`), only if slice C reports a reachable panic in
  C5; otherwise note in `docs/memory-leaks.md` that R11 is covered by `runtime/tests/text-owned.c` — covers: R11.
- [ ] D13 `src/driver/bounds.byn`, after "bound: string-frees" (`:340`), with the helper that test uses:
  `bound: text: 1,000,000 reassignments of a Text local stay under 64 MB` (first acceptance criterion; assert
  exit 0, the printed length, the peak) — covers: R2.
- [ ] D14 Docs: `docs/memory-leaks.md` gets a line on the Q31 row (`:109`) and the spec 033 rows (`:185-189`)
  saying what a `Text` now frees and that `string` producers are unchanged until R5; a `changelog.d/` fragment
  (`### Added`: `Text`, BYN2308, BYN3308) in the form of `changelog.d/2027-01-01-0-5-11-fixes.md`;
  `033-spec.md` status line and its four open questions pointed at the plan — covers: R12 (staged).
- Verify slice D (`wp1` or `bayan-test01`, after T9.1):
  `"$BAYAN_EXE" test tests/cases --only 'diag/text-'`, `--only 'run/text-'`, `--only 'run/leak-shape-text-'`;
  `printf 'run/text-borrow\nrun/text-read-parity\nrun/text-arena\n' > tmp/text-also.txt` then
  `bash scripts/hardening/sanitize.sh --leak-shapes --also tmp/text-also.txt` (exit 0; `git diff --stat
  scripts/hardening` empty); the bound by the selector `bounds.byn`'s other bounds use; `bash scripts/docs/check.sh`.
- Commits: `test: Text diag and run cases (spec 033)` (inputs), `test(bounds): Text reassignment bound`,
  `docs: Text in memory-leaks, changelog fragment (spec 033)`.

## T9 — Join (serial, after the slices)
- [ ] T9.1 Merge A, B, C, D; build stage 1; `BAYAN_UPDATE=1 "$BAYAN_EXE" test tests/cases` over the three new
  selectors of slice D writes the expected files; read each before committing — covers: R9 — done when: a commit
  holds only new expected files (`golden-commit-check.sh` passes).
- [ ] T9.2 The plan's five break-tests, each recorded and reverted — covers: L-a — done when: all five fail as
  the plan says.
- [ ] T9.3 Zero regressions: `bash scripts/test.sh --jobs 8` on `wp1`; `git diff --stat <base> -- tests/cases`
  lists only `text-*` and `leak-shape-text-*` files plus `FREEZE.tsv` and `emit/run-c.sha256` rows for them;
  `bash scripts/ci/freeze-check.sh HEAD` — covers: roadmap exit bar — done when: all three hold.
- [ ] T9.4 Sanitizers on Linux: `bash scripts/hardening/sanitize.sh --leak-shapes --also tmp/text-also.txt` and
  `bash scripts/hardening/sanitize.sh --lsan`; no row added or raised in `lsan-ratchet.tsv` or
  `leak-shape-gaps.tsv` — covers: L-a — done when: both exit 0.
- [ ] T9.5 `bash scripts/dev.sh regen-bootstrap`, `bash scripts/ci/bootstrap-check.sh`, in its own last commit
  `build(bootstrap): regenerate for spec 033` — covers: — — done when: the regenerated seed builds `src/driver`.
- [ ] T9.6 Land through the queue (`scripts/agents/land-branch.sh`); tick the 0.6.0 row's exit criteria in the
  landing note — covers: — — done when: the gate is green.
