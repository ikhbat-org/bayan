# Handoff to a cloud session (ccc): finish `feat/if-let-narrowing` (take() hover, dev merge) so it can land
Status: open
Release: unscheduled (planned for 0.5.0)
Sources: docs/handoffs/2026-12-08-unmerged-branch-plan.md (row 4), docs/plans/2026-12-06-028-lsp-checker-hover.md
(on dev; its T0 waits on this branch), the `narrowing-*` and `take-*` cases under `tests/cases/diag/`

Written 2026-12-08 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/if-let-ccc`, cut from `feat/if-let-narrowing` plus two commits that carry the last hover work
(`be10f6cc77` source, `e54d2172cd` recorded sessions). Read `AGENTS.md` first, then this file.

The main session cannot see your screen. It only reads what you push to this branch. Push early and often.

## Where it stands

- **Compiler side is done.** `if let`/null-check narrowing, the owner's decision to allow `take()` on a narrowed
  optional (BYN2247 dropped there, `take()` returns the payload), and Neon's four soundness fixes (inner-scope and
  guarded `defer`, writable `dyn ref` alias, reordered named args / struct fields) are merged on this branch, each
  gated. Do not change `src/` unless step 3 finds a real failure.
- **Hover is not done.** `bayan-lsp` has no checker, so `editors/language-server/src/server/server.byn`
  (`isNarrowed`, `optionalTake`) guesses from tokens whether `x.take()` returns `T` or `T?`. Two review rounds kept
  finding shapes where hover said `-> T` and the compiler said `T?`. The last change (`be10f6cc77`) turns the guess
  into a whitelist. Its gate (round 3) left four items open, listed below. Plan 028 will later replace this guess
  with the checker's own answer, so keep the code small: when in doubt, `-> T?`.

### The whitelist rule (G1–G7, from the gate criteria)

`-> T` only when every condition holds; any doubt, any shape not listed, `-> T?`. Losing `-> T` on shapes the
compiler narrows is accepted; showing `-> T` where the compiler says `T?` is not.

- G1 Receiver: the token before the path's first identifier is not `.`, `]`, `)` or `>`; the path is identifiers
  joined by `.` only (no `[`, `(`, `<`).
- G2 The narrowing source is exactly one of: (a) the `{ }` body of `if p is not null` (also
  `... && p is not null`), (b) the `else { }` body of `if p is null`, (c) after `return|break|continue if p is null`
  earlier in the same block, (d) after `if p is null { …; return }` (body ends in `return`, `break` or `continue`)
  earlier in the same block. The whole condition sits on one line. `||`, `!` → `T?`.
- G3 Between the narrowing point and the take, the path's root identifier does not occur at all.
- G4 No `while`, `for`, `loop` or `defer` between the narrowing point and the take, and the take is not inside a
  loop or defer body opened after it.
- G5 Every hover in `sessions/hover-take-narrowing-shapes` keeps its output except moves from `T` to `T?` explained
  by G1–G4; one hover per Neon shape below (all `T?`); `l044.law.test.sh` reports all sessions same; the existing
  `hover-take-narrowed` session unchanged; `INDEX.tsv` row text matches.
- G6 Probe each new snippet with this branch's compiler (`bayan-stage1 types` / `check`), not an installed `bayan`.
- G7 No changes under `src/`; net code in `isNarrowed` shrinks or stays flat.

### Open after gate round 3 (fix these)

1. **G2 shape (d):** `server.byn` treats a block as exiting when it holds a *conditional* exit. Probe:
   `if xs is null {\n return 0 if c\n}\nlet t = xs.take()` hovers `-> List<string>`; the compiler gives
   `List<string>?`. Only an unconditional last statement counts.
2. **G3 inside methods:** the root check only looks for the root's text, so inside `void m(ref this)` a field `xs`
   used without `this.` and a call like `clear()` that sets it to null are missed. Probe:
   `if xs is not null {\n clear()\n let t = xs.take()` hovers `-> List<string>`; compiler `List<string>?`. Inside
   a method body, any call on the implicit receiver (a bare call to a method of the enclosing type) or any `this`
   between narrowing and take → `T?`.
3. **G2/G5 `&&` regression:** session `hover-take-narrowing-shapes` id 3 (`if true && xs is not null {`) went from
   `-> List<string>` to `-> List<string>?` (the scan needs the path right after `if`); the compiler gives
   `List<string>`. Either restore it (an `&&` chain of terms where the narrowing test is one term) or keep `T?` and
   record the move with the compiler's verdict, as G5 allows. Keep `INDEX.tsv` honest either way (it still says
   "(also with &&)").
4. **G5/G6 evidence:** in *Status*, list every session id whose hover moved to `T?` with the compiler's verdict, and
   `T` or `T?` per new snippet.

Neon's five shapes that must all hover `T?` (already in the session inputs; keep them): `items[0].dishes.take()`
with a local `dishes` narrowed; a multi-line `while (\n true\n) { let t = xs.take() }`; a multi-line
`defer consume(\n xs.take()\n)`; `a.reset<i64>()` before `a.dishes.take()`; `if xs is not null && clear(ref xs) {`.

## Outcome wanted, in order

1. Fix open items 1–4 in `server.byn`, re-record with `editors/language-server/sessions/record.sh`, run
   `l044.law.test.sh` and `record.sh --check`. Break test: undo one fix → its session hover changes → restore.
2. **Merge `dev` in** (`git fetch origin dev; git merge --no-ff origin/dev`). Expect conflicts in about 8 files.
   Keep both sides' intent; for expected files (`.diag`, `.out`, `out.jsonl`, `run-c.sha256`) never hand-merge:
   take dev's, then regenerate with `BAYAN_UPDATE=1` / `record.sh` after the build. Any expected line that then
   differs from both parents is a *Question*.
3. Regenerate `bootstrap/bayan.c` in its own commit (`$BAYAN_EXE build --emit-c --mode safe --package src src/driver >
   bootstrap/bayan.c`, then `cp runtime/bayan-rt.h runtime/bayan-rt.c bootstrap/`; check with
   `bash scripts/ci/bootstrap-check.sh`) and update `tests/cases/emit/run-c.sha256` the way its lines were made.
4. Run `--only 'diag/'`, `--only 'run/'`, `--only 'emit/'`, the `src/semantics` and `src/emitter` test blocks, and the
   language-server tests (`editors/language-server` test script and `l044.law.test.sh`). Report counts.

## Protocol

1. **First push within 15 minutes:** a `docs: ccc started` commit touching *Status* below;
   `git push origin feat/if-let-ccc`.
2. **After each step:** commit, update *Status* (done/blocked, what ran and its counts, the break test), push.
3. **Blocked or a spec gap:** write it under *Questions* (the most conservative option you took meanwhile), push, go on.
   Nobody is watching live.
4. **Finished:** last line of *Status* is `DONE <short sha>`; push. The main session runs the full suite on wp1,
   Windows, the laws, reviews and merges. No PR, no merge into another branch.
5. Follow-up messages from the main session may arrive in this conversation; treat them as instructions from the same
   owner-run session that wrote this file.

## Rules

- Commits: Conventional prefixes, no AI attribution lines, no `Co-Authored-By`.
- **Source, case/session inputs and expected/recorded output in separate commits.** Expected files come from
  `BAYAN_UPDATE=1` or `record.sh`, never typed. Install `scripts/ci/pre-commit.sh` as `.git/hooks/pre-commit` (a
  two-line wrapper that `cd`s to the top of the work tree and runs it); `bash scripts/ci/freeze-check.sh` before each
  push.
- No test is weakened, skipped or given a longer timeout. No `in` parameter modifier in new code (spec §10).
- **Scope (yours):** `editors/language-server/src/server/server.byn`, `editors/language-server/sessions/` (the
  take-hover sessions and `INDEX.tsv`), the dev merge and its conflict resolutions, `bootstrap/` (regen only),
  `tests/cases/emit/run-c.sha256`, regenerated expected files, `work/todo.md` (LOW lines), this file, one entry in
  `docs/bayan-progress-log.md`.
- **Not yours:** new language behaviour, `runtime/`, `lib/`, plan 028's checker work, anything 027 or 030.
- Never force-push, delete a branch, or push to `dev`/`main`. Main thread only: no subagents.

## How to build and test

1. `bash scripts/bootstrap-build.sh --out tmp/ccc` builds `tmp/ccc/bayan-stage1`; `export BAYAN_EXE=$PWD/tmp/ccc/bayan-stage1`.
   Rebuild after the dev merge.
2. Build `bayan-lsp` the way `editors/language-server/sessions/record.sh` expects (read its header).
3. You run Linux only. List every macOS/Windows check as "not run here".

## Status

- 2026-12-08 brief written; waiting for the session to start.
- 2026-12-08 ccc started: building stage1 and bayan-lsp, then step 1 (open items 1–4).
- Step 1 done (`b7e819849` source, `37abcd828` inputs, `272f9d3be` recorded). Fixes in `isNarrowed`:
  item 1: a `return|break|continue` counts as the block's exit only with no `if` later on its line;
  item 2: probing showed the compiler narrows no field at all (bare `xs` and `this.xs` in a method both stay `T?`, even
  with nothing between check and take), while a local or parameter in a method stays narrowed after a bare call
  (`clear()`), since a call cannot reach it. So instead of "bare call or `this` → `T?`" the rule is: the path's root must
  resolve to a local or parameter, else `T?` (covers the probe, `this.xs`, and the no-call case the brief's rule missed);
  item 3: restored: the `is not null` test may be any term of a top-level `&&` chain on one line; `||`, `or`, `!`, `not`,
  `?`, `:` anywhere → `T?`; a term inside parentheses is not seen (`T?`).
- G5/G6 evidence (`hover-take-narrowing-shapes`; compiler = `tmp/ccc/bayan-stage1 types` on the snippet as its own module):
  moved: id 3 `T?` → `T` (compiler `List<string>`). No id moved from `T` to `T?`; ids 2–39 otherwise unchanged.
  New ids (hover / compiler): 40 `return 0 if c` in `is null` body: `T?`/`T?`; 41 `Pot.m1` field after `clear()`:
  `T?`/`T?`; 42 `Pot.m2` field, nothing between: `T?`/`T?`; 43 `Pot.m3` `this.xs`: `T?`/`T?`; 44 `Pot.m4` local after
  `clear()`: `T`/`T`; 45 `xs is not null && true`: `T`/`T`; 46 `c && (true && xs is not null)`: `T?`/`T` (accepted
  loss); 47 `c ? true : xs is not null`: `T?`/`T?`; 48 `c && xs is not null || c`: `T?`/`T?`. Before this change ids
  40–43 hovered `T` (the four wrong ones). Neon's five shapes (ids 28–31, 33) unchanged `T?` or no hover.
- Break tests (each fix undone, bayan-lsp rebuilt, session re-recorded): item 1 → id 40 `T?`→`T`; item 2 (kind check
  removed) → ids 41, 42 `T?`→`T`; item 3 (no `&&` terms) → id 3 `T`→`T?`. Restored; all same.
- `record.sh --check` (= what `l044.law.test.sh` replays), all sessions: same except `bare-uri-case` and
  `close-keeps-doc-when-reload-denied`, which differ identically with the pre-change server: they need a
  case-insensitive file system and a non-root user (this container is Linux, root). Not run here: macOS, Windows.
- Step 2 blocked (merge aborted, tree clean at the step-1 head): `git merge --no-ff origin/dev` gave 6 conflicts,
  all resolved (bootstrap/bayan.c: dev's, regenerated in step 3; questions, progress log, DIVERGENCES.tsv, todo: union of
  both sides, questions sorted by number; docs/DIAGNOSTICS.md: `scripts/docs/gen-diagnostics.sh --write`), but the merge
  commit was refused by the pre-commit hook installed as the brief says (see Q-ccc-2). Waiting for the owner's answer.
- G7 not met: `isNarrowed` grew 77 → 92 lines plus a 7-line `pathAt` helper (see Questions).

## Questions

- Q-ccc-2 (blocks step 2): the brief's two-line pre-commit wrapper runs `scripts/ci/pre-commit.sh` on every commit,
  and the merge commit stages dev's expected files with other files, so it is refused. The script's header says the
  global hook skips merges. This session may not commit with `--no-verify` or change the hook without the owner's
  go-ahead; asked in the conversation. Meanwhile the merge was aborted.

- Q-ccc-1 (G7): fixing items 1–3 grew `isNarrowed` by 15 lines (+7 for `pathAt`). Cheapest cut if wanted: drop the
  `&&`-term restoration (item 3 allows `T?`) and the parenthesis depth, about 10 lines. Kept meanwhile, since id 3 then
  matches the compiler again; say if G7 outranks it.
