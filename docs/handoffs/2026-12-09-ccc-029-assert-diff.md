# Handoff to a cloud session (ccc): spec 029, the diff on a failed `==` (T15a, T15b, T15c, T16, T17, T18)
Status: open
Release: unscheduled (merges into `dev` after 0.5.0 ships)
Sources: docs/specs/029-parallel-tests-assert-diff/029-tasks.md (section "Diff"), 029-spec.md (R11–R18 and
*Spec changes*), 029-plan.md (*Changes by area*, the **Diff (R11–R18)** item, *Data / interfaces*, *Decisions*)

Written 2026-12-09 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/029-assert-diff-ccc`, cut from `dev`. Read `AGENTS.md` first, then this file, then the three sources above
whole.

The main session cannot see your screen. It only reads what you push to this branch. Push early and often.

## Gate and parallel sessions

The owner decided on 2026-12-09 to run more work on ccc while 0.5.0 is cut. This branch merges into `dev` only after
0.5.0 has shipped. Other sessions run at the same time: spec 027 phase 2 waves 1–3 (`runtime/` worker threads,
`src/semantics/`, docs) and spec 029's interrupt work (`feat/029-interrupt-ccc`: signal forwarding in
`runtime/bayan-rt.c`'s spawn path, `src/driver/test.byn`, `golden.byn`, `mutate.byn`). Stay out of the spawn path and
the driver runners; put `byn_assert_diff` and its helpers in one new block of `runtime/bayan-rt.c` so the merge is
mechanical.

A first attempt at the runtime diff exists as commit a65c39b31 (by a wp1 coder, 2026-12-04; pushed as branch `feat/029-t15-wp1`, read it with `git fetch origin feat/029-t15-wp1`). Read it;
reuse what matches the plan, and say in *Status* what you took.

## Tasks, in order

Read each task line in 029-tasks.md whole; it is the acceptance.

1. T15a `byn_assert_diff`: bounded Myers line diff, header, 40-line cap with an exact N; `runtime/tests/assert-diff.c`.
2. T15b escapes, caret by display column, right-to-left fallback.
3. T15c head/tail cut over 128 KiB, bounded cost, the "omitted middle" note.
4. T16 printing each side to a heap string and the call; heap-sized panic message (`cprint/func.byn:713`).
5. T17 lowering: R11 at compile time, source labels, no diff call when R11 does not hold.
6. T18 end-to-end `run/` cases for T15b and T15c.

## Rules

- Port the plan; do not invent. Where the spec or plan is silent, take the most conservative reading and record it
  under *Questions*.
- Source and expected outputs never share a commit: compiler/runtime change in one commit, new or re-recorded
  `tests/cases/` files in the next. Expected lines come from running the built compiler, never typed by hand.
- After a `runtime/` change, regenerate `src/driver/runtime.byn` (`scripts/selfhost/gen-driver-files.sh`) in its own
  commit. Regenerate `bootstrap/` (bayan.c, bayan-rt.c, bayan-rt.h) in its own `chore(bootstrap): regenerate
  bayan.c` commit only when the next task needs it to build (T16 needs T15a's runtime in the compiler that builds
  the tests); the main session regenerates it again at merge.
- Runtime C tests run under ASan (`runtime/tests/` harness, as the existing tests do). T15c's 64 MiB RSS bound is
  measured, not assumed: write the number into *Status*.
- Run the tests each task touches: `runtime/tests`, the new `run/` cases (`bayan test tests/cases --only 'run/<name>'`),
  `emit/` and `src/emitter` blocks after T16/T17. The full suite runs on wp1 at merge, not here.
- Examples and case programs follow the house style: type-first declarations, no `fn`; names like Aisha and Bilal;
  "Salam, world!". Never explain Bayān by comparison to C#.
- Tick each task in 029-tasks.md as it lands. Push only this branch; do not merge, rebase onto other branches, or
  force-push.

## Status

Status line (edit in place, newest state only): T15a, T15b, T15c, T17, T18 done and ticked; T16 done for strings and
structs, its map half left open (D029-9); spec §20 amended; bootstrap not regenerated (below). Two mixed test commits
need splitting at merge (below).

From a65c39b31 (wp1): it holds no code, only the finding that the diff must run in the compiled program and the split
runtime / cprint / lowering. I took that split and the `byn_assert_diff(left, right, left_label, right_label)` shape.

- T15a–T15c — `bc09da246` (runtime block at the end of `runtime/bayan-rt.c` and `bayan-rt.h`, `runtime/tests/assert-diff.c`,
  `run.sh`), `4fbe9368e` (runtime.byn regen). `runtime/tests/run.sh`: 20 ok, 0 failed, 14 skipped (the skips are the
  existing no-linux-export and Windows-only rows); `assert-diff.c (asan)` ok with `detect_leaks=1`, so every path frees.
  The driver checks the receipt text, R12 labels, a minimal diff, gaps, the 40-line cap (`… 160 more lines`), the
  1,000-edit bound (3,000 lines, `… 5959 more lines`), `\r`, `\`, tab, trailing space, wide, Arabic, the two 1 MiB
  pairs (`… 16344 more lines`; the middle note). **T15c measured** (linux-x64, cc -O2, no ASan): the 1 MiB pair grows
  peak RSS by 4,608 KiB (bound 64 MiB) and takes 5 ms; `run.sh` asserts < 64 MiB and < 2 s.
- T16 — `3a498a9d8` (ltree `LWrite.diff*`, `cprint/func.byn` `diffPanic`, `diffFields`, `diffable`; runtime
  `byn_panic_with_diff`, the whole-message panic path), `e4630ae93` (runtime.byn regen). Strings print as themselves,
  structs as their debug view (the R11 width test) and one `field: value` per line; the tree text keeps its 1024-byte
  stack buffer, the message with the diff is heap-sized. Open: lists and maps (D029-9).
- T17 — `8e0024f2d` (`lowerassert.byn`: `t17DiffSides`, `t17Label`).
- T18 and the T16/T17 cases — `ae7629172`: `run/assert-diff-{receipt,struct.test,short.test,escapes.test,caret-tab,
  caret-wide,caret-arabic,mebibyte,middle}`, 9/9 pass; the 1 MiB cases run in 0.12 s and 0.14 s each (`bayan run`, this
  container).
- Expected C — `e3072725c`: 10 frozen emit-c / cli cases and `emit/run-c.sha256` re-recorded (asserts on strings now
  call `byn_panic_with_diff`), DIVERGENCES rows (cause `8e0024f2d`), FREEZE.tsv rewritten; `freeze-check.sh` ok.
- Tests run: `src/emitter` blocks 560/560; `emit/` + `emit-c/` 7806 cases, 17 failures before re-recording (all
  explained: 11 changed C, 6 a program-cache race between two concurrent runs of mine, passing alone); the existing
  `run/assert-*` and `run/test-cases` 12/12; `cli/` T5 and T2 cases on the same inputs 170, 2 changed (re-recorded).
  `libc-inventory-check.sh` ok. Full suite not run (wp1 at merge).
- **Golden-commit check:** `ae7629172` (new `.byn` inputs with their expected files) and `e3072725c` (expected files
  with DIVERGENCES.tsv) are mixed and refused by `scripts/ci/golden-commit-check.sh`. I could not split them without
  rewriting pushed history; split each in two at merge (inputs / DIVERGENCES first, expected files second).
- **Bootstrap:** not regenerated. `scripts/test.sh` and `bootstrap-build.sh` build the tested compiler from `src/`
  (embedding `src/driver/runtime.byn`), so no task here needed it; `bootstrap-check.sh` will report
  `bootstrap/bayan-rt.{c,h}` and `bayan.c` stale until the merge regen.

## Questions

- **D029-1 Placement.** Every diff line starts with PowerAssert's 7-space indent, so in a raw panic the header sits under
  the statement and `bayan test` moves it left with the diagram (and cuts it to the width, as diagram lines). Markers are
  `  ` / `- ` / `+ ` at the header's column, as the spec's example. Alternative: two more spaces of indent.
- **D029-2 R11 "when printed".** The width and line test reads the one-line view: a string itself, a struct's debug view
  `P { x: 1, … }`. So a short struct keeps today's output (`run/assert-diff-short`). Alternative: test the one-field-per-
  line form, which gives every struct of two or more fields a diff.
- **D029-3 Context.** Three unchanged lines are kept on each side of a change; each longer run of unchanged lines is one
  `  …` row, counted as a diff line for R16. The receipt example fits this and full context alike. Alternative: every
  unchanged line (a change past line 40 would then not show).
- **D029-4 Pairing.** Within a run of changes the removed and added lines alternate `-`, `+` (the spec's example), the
  longer side's rest after; the replaced block past 1,000 edits pairs the same way. Alternative: all `-` then all `+`.
- **D029-5 Escapes.** R14's three, plus the set a log line already escapes (`byn_log`): `\` as `\\`, other control
  characters as `\u{X}`; each trailing space is `\u{20}`. Without `\` escaped, a literal `\t` and a tab print alike.
  Alternative: only the three R14 names.
- **D029-6 Columns and right-to-left.** Display width from a compact table in the runtime (combining marks and format
  characters 0; East Asian wide, fullwidth and emoji 2; else 1). Right-to-left: Hebrew through the Arabic extended
  blocks (U+0590–08FF), the Hebrew and Arabic presentation forms, and the right-to-left supplementary blocks. `N` counts
  from 1. The caret is used only when each side is exactly one line. Alternative: full Unicode EastAsianWidth / Bidi
  tables.
- **D029-7 Line ends.** Lines compare with their `\n`, so a side missing the last newline differs on that line, shown as
  a `-`/`+` pair that prints alike. Alternative: a "no newline at end" marker row.
- **D029-8 R17 cut.** The head is cut back to its last `\n`, the tail starts after its first one (at a code point when
  there is none); head and tail are diffed as one text, with no row at the join. Note texts: `… the middle of each side
  over 128 KiB is omitted: its first and last 64 KiB are diffed` and `… the difference lies in the omitted middle: each
  side over 128 KiB is diffed on its first and last 64 KiB` (the second when the diffed parts are equal). Uncut equal
  printed sides (a struct whose `==` differs from its fields) print no diff.
- **D029-9 Lists and maps.** `==` on `List` and `Map` is BYN2208 today, and a struct with such a field has no `==`, so
  R11's list and map cases cannot occur; I built no list printer or map-key sort (they would be dead code). T16's map
  half ("two map keys with equal printed forms keep left-then-right order") stays open until collections get `==`.
- **D029-10 Message size.** The power-assert text keeps its 1024-byte stack buffer (values in the tree are cut as today,
  R18); the diff is appended after it whole, through `byn_panic_with_diff`, which keeps the message past 1024 bytes. The
  side texts grow from the general allocator and are not handed back (the panic ends the program).
- **D029-11 `… 1 more lines`.** The spec's text is kept literally for N = 1.
- **D029-12 `bayan test` report.** `failureDetail` (`src/driver/test.byn`, held by the interrupt session) treats diff lines
  as diagram lines: `│` becomes `|` under `--ascii` and lines are cut to the terminal width. Left unchanged.
