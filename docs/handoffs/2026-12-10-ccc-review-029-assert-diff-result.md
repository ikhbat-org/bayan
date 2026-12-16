# Result: independent review of 029-assert-diff (`4df7f1581c..439b7152df`)
Status: done (review); the work lands through the normal gate
Release: unscheduled (merges into `dev` after 0.5.0 ships)
Sources: `docs/handoffs/2026-12-10-ccc-review-029-assert-diff.md` (brief), `docs/handoffs/2026-12-09-ccc-029-assert-diff.md`
(the reviewed work), `docs/specs/029-parallel-tests-assert-diff/029-{spec,plan,tasks}.md`

Reviewed 2026-12-10 by a cloud session. Lenses: correctness, then consequence. Compiler for the probes: stage 1 of
`scripts/bootstrap-build.sh` (builds `src/` with the runtime in `src/driver/runtime.byn`). Probes live in `tmp/rv/` (not
committed).

## Findings

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| HIGH | `runtime/tests/run.sh:273` (now :277) | `ASAN_OPTIONS=detect_leaks=1` on every host. LeakSanitizer is Linux-only; macOS clang's ASan stops with "detect_leaks is not supported on this platform". | CI `macos-latest` runs the runtime part (`--skip golden`); Apple clang links `-fsanitize=address`, so the row runs, aborts and is `FAIL assert-diff.c (asan)`: CI red on macOS once this lands. | read (run.sh, ci.yml matrix, documented ASan behaviour); not run, no macOS here | `b01c63558` |
| MEDIUM | `runtime/bayan-rt.c` `byn_diff_wanted` (was :5259) | R11's width test escaped the whole one-line view into a heap buffer before counting 80 columns. | Two 32 MiB one-line sides: peak RSS +164 MiB (64 MiB sides: +320 MiB). R17: "time and memory are bounded for any input size". | ran: `tmp/rv/wanted.c` (64 MiB side +327,964 KiB); `assert-diff wide` before the fix: `rss 164284` | `b01c63558` |
| MEDIUM | `runtime/bayan-rt.c` `byn_diff_escaped` (was :5071) | A struct's lines come from the debug view, which already writes `\` as `\\`; the diff escaped it again. | `Row { path: "C:\\Users" }` printed `- path: "C:\\\\Users"`; a newline in a field printed `\\n` (reads as a backslash and `n`), a quote `\\"`. | ran: `tmp/rv/p5d`, `p6d`; `run/assert-diff-struct-escapes` against the old compiler: `actual line 5: - path: "C:\\\\Users\\\\Aisha\tq"` | `b01c63558` (runtime), `7be87dee4` (regen), `2392c1c6e` / `90f540be2` / `faa202c6e` (case) |
| LOW | `runtime/bayan-rt.c:5209` | A one-field struct over 80 columns gets a caret; R15 names single-line strings. | `struct Note { string text }` with two 90-column texts shows `^` under the field line. | ran (`tmp/rv/p4d`) | `work/todo.md` |
| LOW | `runtime/bayan-rt.c:5241` | Diff rows have no width bound (a 64 KiB cut line, or an uncut 128 KiB line, prints whole, up to 6× when escaped). | A 200 KiB one-line side against `x` printed a 131 KiB row. | ran (`tmp/rv/cut.c`) | `work/todo.md` |
| LOW | `runtime/bayan-rt.c:5131` | A difference inside an escape (`\r` vs `\t`) puts the caret under the escape's second character, not its `\`. | `a\rb` vs `a\tb`. | read | `work/todo.md` |
| LOW | `runtime/bayan-rt.c:5096` | R12 labels are written raw: a tab in a side's source text is not escaped. | `assert f(\t"x") == y` style source. | read | `work/todo.md` |
| LOW | `runtime/bayan-rt.c:122` | `free(byn_panic_long)` is dead: no panic is recovered, so a second owned message never follows. | none (comment misleads). | read (`byn_panic_resume`, cprint `pushPanicHandler` always resumes) | `work/todo.md` |
| LOW | `runtime/tests/assert-diff.c:109` | T15c's RSS bound is measured on `byn_assert_diff` in the C driver, not on the test child as the acceptance says. | The panic path's own cost (R11 test, message copy) was unmeasured; the R11 part is now covered by `assert-diff wide`. | read | `work/todo.md` |

Shown wrong and dropped: Myers minimality and op consistency (fuzzed 200,000 random pairs against an LCS table under
ASan + UBSan, 0 bad: `tmp/rv/fuzz.c`); the R17 cut at a side with no `\n`, one side cut, sides differing only in
length (`tmp/rv/cut.c`, all correct); adversarial 128 KiB inputs (periodic lines, 999 spread edits, all-blank lines:
1–6 ms each); a side evaluated twice by the diff (`tmp/rv/p1d`: once); generic and nested structs (`p2d`, `p3d`: right);
R18 output unchanged (`assert-diff-short` same under stage 0 and stage 1); `-Wall -Wextra` on the new block (gcc, clang:
clean); thread safety (`byn_panic_long` and the panic state are `_Thread_local`, the width tables `static const`).

## The fixes

- `byn_diff_wanted` counts the escaped columns in place and stops at the 81st: O(1) memory for any side.
- `byn_panic_with_diff` escapes `\` only for a string side, recognised as a side passed as its own view (what cprint
  `diffPanic` emits for strings); `byn_assert_diff` keeps escaping it. No emitted C changes, so no frozen expected C
  moved. Documented in `bayan-rt.h`. Spec §20's "`\` ... escaped" still holds: a struct line shows the debug view's `\\`.
- `run.sh`: `detect_leaks=1` on Linux only, ASan without the leak check elsewhere. New rows: `assert-diff.c wide` (the
  32 MiB pair stays under 64 MiB) and `assert-diff.c fields` (a struct's debug lines through `byn_panic_with_diff`).
- New case `run/assert-diff-struct-escapes` (input, then expected, then its `run-c.sha256` line and `FREEZE.tsv` rows;
  the existing DIVERGENCES `emit/run-c` row already names "the assert-diff-* inputs are new").

## Tests run

| command | result |
|---|---|
| `bash runtime/tests/run.sh` (before the fix) | 20 ok, 0 failed, 14 skipped |
| `bash runtime/tests/run.sh` (after) | 22 ok, 0 failed, 14 skipped (`assert-diff.c (asan)`, `rss`, `wide`, `fields` ok) |
| `bayan test tests/cases --only 'run/assert-'` (before / after) | 21/21 passed; 22/22 with the new case |
| `bayan test tests/cases --only 'run/'` (after) | 464 passed, 3 pending (unchanged pending), 0 failed |
| `bayan test tests/cases --only 'emit/'` (after) | 1/1 passed |
| `scripts/selfhost/gen-driver-files.sh --check` | ok |
| `scripts/ci/freeze-check.sh HEAD` | ok (56,881 frozen files) |
| `scripts/ci/golden-commit-check.sh HEAD~5..HEAD` | clean (5 commits) |

Not run here: `src/emitter` blocks and `emit-c/` (no emitter change in this review), the full suite (wp1 at merge).

## Break-checks

- `assert-diff wide` with the runtime reverted: `rss 164284` (bound 65,536) → fails; restored: `rss 2364`.
- `assert-diff fields` with the runtime reverted: prints the message with `C:\\\\Users` → fails; restored: `ok`.
- `run/assert-diff-struct-escapes` with a compiler built from the pre-fix `runtime.byn` (`tmp/bb-old`): 1 failed,
  `actual line 5: - path: "C:\\\\Users\\\\Aisha\tq"`; current compiler: passes.
- `run.sh` leak flag: no break-check possible here (needs macOS); the Linux path still runs with `detect_leaks=1`.

## Tasks and questions

- Ticks: T15a, T15b, T15c, T17, T18 meet their done-when lines (T15c's RSS: see the LOW above). T16 is correctly left
  open (map half, D029-9).
- D029-5 was not the conservative option (the plan lists only `\r`, tab, trailing spaces), and its `\` escape caused the
  struct double escape. Kept for strings, since spec §20 now says it; dropped for struct lines. Owner: confirm, or go
  back to the plan's three escapes.
- D029-1–4, 6–12: consistent with the spec; D029-2 (one-line view for R11) and D029-9 (no dead list/map printers) are
  the conservative readings.

## Open points for the owner

- `docs/lessons/for-ai.md`, which the brief names, does not exist in this tree.
- The two mixed test commits of the reviewed work (`ae7629172`, `e3072725c`) still need splitting at merge (handoff).
- `bootstrap/` is stale for the whole branch (regenerated at merge, as the brief says).
- The macOS fix is untested until CI runs on `macos-latest`.
