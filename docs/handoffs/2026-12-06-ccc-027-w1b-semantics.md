# Handoff to a cloud session (ccc): spec 027 wave 1 B, semantics (T42, T102, T161, T50, T52, T90, T91, T159, T160, T96)
Status: open
Release: 0.5.0
Sources: docs/specs/027-concurrency/027-tasks.md, docs/handoffs/2026-12-04-ccc-027-t40-emitter.md (*Questions* 1, 2, 15)

Written 2026-12-06 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/027-w1b-semantics-ccc`, cut from `feat/027-effects` at the commit that adds this file. Two other cloud sessions
work at the same time on `feat/027-w1a-scope-ccc` and `feat/027-w1c-runtime-ccc`; the file lists below keep the three
apart. Read `AGENTS.md` first, then this file, then `docs/specs/027-concurrency/027-spec.md` (R1–R3, R6, R6b, R8, R8b,
R9, R12, R12b, R14) and `027-plan.md` (*Semantics*), then Questions 1, 2 and 15 of the T40 handoff above: they say what
`region2.byn` needs for T50.

The main session cannot see your screen. It only reads what you push to this branch. Push early and often.

## Outcome wanted

The concurrency checks the spec names are live in the checker: effects on every suspending and process operation
(T42), the `workers:` rule (T102), the `defer failing (e)` note (T161), `Task<T>` escape and the concurrency help line
on borrows (T50, T52), borrowed items in channels (T90, T91), `CancelSource` copies (T159), `spawn { … }` (T160) and
`provide io:` (T96). Each task ticked in `027-tasks.md` with its `diag/` case, an explain page where the task names
one, or written up under *Questions* with the conservative option taken.

## Protocol

1. **First push within 15 minutes:** a `docs: ccc started` commit touching *Status* below; `git push origin feat/027-w1b-semantics-ccc`.
2. **After each task:** commit, update *Status* (one line per task: done/blocked, the selectors run and their counts,
   the break test), push.
3. **Blocked or a spec gap:** write it under *Questions* (the most conservative option you took meanwhile), push, go on
   with the next task. Nobody is watching live. Do not invent behaviour the spec does not state.
4. **Finished:** last line of *Status* is `DONE <short sha>`; push. The main session reviews and lands the branch.
   No PR, no merge, no other branch.
5. Follow-up messages from the main session may arrive in this conversation; treat them as instructions from the same
   owner-run session that wrote this file.

## Rules

- Commits: Conventional prefixes, no AI attribution lines, no `Co-Authored-By`.
- **Source and expected files in separate commits.** Expected files come from `BAYAN_UPDATE=1`, never typed; the
  expected-file commit message names its cause (the source commit sha or the T-id). The cloud clone has no global
  hooks: install `scripts/ci/pre-commit.sh` as `.git/hooks/pre-commit` (a two-line wrapper that `cd`s to the top of
  the work tree and runs it). It refuses a mixed commit and stages the `tests/cases/FREEZE.tsv` rows itself; check
  with `bash scripts/ci/freeze-check.sh` before each push. Read every regenerated expected file before committing it.
- No `in` parameter modifier in new code (spec §10).
- New diagnostic codes: next free in the range the task names (1xxx parser, 2xxx/3xxx semantics, 6xxx effects); each
  gets a `diag/` case and a page under `docs/diagnostics/` through the usual generator.
- **Scope (yours):** `src/semantics/effects.byn`, `region2.byn`, `binder3.byn`, `codes.byn`, `conversions.byn`,
  `src/parser/exprs.byn`, `src/parser/codes.byn`, `docs/diagnostics/**`, new `tests/cases/diag/` cases the tasks
  name, the ticks in `027-tasks.md`, one entry in `docs/bayan-progress-log.md`.
- **Held by the other two sessions, do not edit:** `src/emitter/**`, `src/semantics/binder2.byn`, `ctx.byn` (A);
  `src/semantics/builtins.byn`, `types.byn`, `runtime/**`, `lib/std/**`, `src/driver/**` (C). Need a change there?
  Write it under *Questions* and stop at that task (for `ctx.byn`, say the field you need: A adds a scope-options
  record there and the main session merges both).
- Never force-push, delete a branch, or push to `dev`/`main`. Main thread only: no subagents.

## How to build and test

1. `bash scripts/bootstrap-build.sh --out tmp/ccc` (~2.5 min) builds `tmp/ccc/bayan-stage1`; rebuild after each
   compiler change. `export BAYAN_EXE=$PWD/tmp/ccc/bayan-stage1` before `test` (the selector refuses without it).
2. Selectors per task: `tmp/ccc/bayan-stage1 test tests/cases --only 'diag/<case>'`; before each push all of `diag/`
   (count = the FREEZE `cases diag` row), `typed/`, `run/`, then `tmp/ccc/bayan-stage1 test --package src src/semantics`
   and `... src/parser`. A new error must not fire on any existing `run/` case or on `lib/std` (`run/` all green shows it).
3. Break test once per task: break the behaviour, see its case fail, `git checkout -- <file>`; record it in *Status*.
4. Full suites, Windows and mutation run on the main session's hosts; say in *Status* what you did not run.

## Tasks (read each line in `027-tasks.md`; order below)

1. **T42** effects. Parts may already be in `effects.byn` (`diag/effect-start-undeclared` exists from the L15 rework):
   check each item of the task line against the code, finish the missing ones, tick it. **T102** BYN6013 (the
   run-time trap half waits for the emitter: say so in *Status*, do not touch `src/emitter`). **T161** the note.
2. **T50** read-only borrows, nested locals and `Task<T>` escape in `region2.byn` (Question 1 (a) of the T40 handoff
   gives the shape; (b), ending spawn borrows at `join()`, belongs here too when it needs only `region2.byn`).
   **T52** `diag/task-returned-from-scope`.
3. **T90** BYN3217 live, **T91** its message and page (lands with T90).
4. **T159** `CancelSource` copy, BYN2780.
5. **T160** `spawn { … }` teaching diagnostic with its fix-it (the same-line operand rule stays).
6. **T96** `provide io:`.

## Status

- 2026-12-06: ccc started.
- T42 done (367623b86, f9f2fa1b2): every item was in `effects.byn` except `scope` itself (now `suspend`, at the body's
  `{`) and `process` on `takeStdin`/`takeStdout`/`takeStderr`/`ChildStdin.close` (Q-W1B-1); `Fiber.isCanceled()` shows
  no effect. Case `diag/effect-start-undeclared` extended. `diag/spawn-offset-other-file` re-recorded: its `other.mian()`
  is public and holds a `scope`, so it now gets BYN6002 (correct under R8b; the cross-file borrow check it tests still
  reports nothing). Pre-existing failure fixed: `effects-027.test.byn` wasm32 test expected only `pause`, but
  `check()` suspends through `Fiber.checkCanceled()` since a637afe09. Break test: `scope` rule off -> case fails.
- T102: BYN6013 was already live (`t102EventedWorkers`, `diag/io-evented-workers` passes); the run-time trap waits for
  the emitter, left unticked, `src/emitter` not touched.
- T161 done (same commits): BYN6014 (`// target: 6xxx concurrency`), a warning (Q-W1B-2), at `e` in a function that
  suspends (declared or inferred); page `docs/diagnostics/BYN6014.md` (diagdocs.byn not regenerated, Q-W1B-3); case
  `diag/defer-failing-binding-cancel`. Break test: call removed -> case fails.
  Selectors after T42+T161: diag 1039/1039, typed 18/18, run 422 + 3 pending, `src/semantics` 453/453, `src/parser` 68/68.
- T50 done (a46d9b7f3, 1828f83fa): BYN3004/BYN3002 already carried the help line (T51). New in `region2.byn`:
  `checkTaskEscape` (T40 Q1 (a)): a task returned is BYN3003, stored in a local declared outside its scope body, a
  parameter or `this` is BYN3002; `spawnJoinEnd` (Q1 (b)): a spawn's borrows end at `t.join()` when `t` is the `let`
  the spawn initializes, the join is in a later statement of the same block (expression or `let` statement), and no
  conditional, `??`, `switch`, lambda, `catch`, block expression or `&&`/`||` encloses it; a spawn inside a loop keeps
  the scope end. Spawns are also found by their `Task` conversion, since `spawnCalls` (binder2) has only bare and
  `let` spawns (Q-W1B-5). Case `diag/spawn-borrow-ends-at-join` (new). Break test: escape call removed and join end
  reverted -> both cases fail.
- T52 done (same commits): `diag/task-returned-from-scope` (BYN3003 twice, BYN3002 once, a joined task clean).
  Selectors: diag 1041/1041, typed 18/18, run 422 + 3 pending, `src/semantics` 453/453.
- T90, T91 done (873c28b39 and the next commit): `checkChannelItems` (region2.byn, run from `checkSpawnBorrows` before its
  scope test) reports BYN3217 at each `Channel<T>.open` whose `T` holds a reference: `isBorrow` (span, text view,
  `dyn ref`, function, `StrBuf`), or one inside a tuple, optional, array, `Untrusted`, struct field or union variant.
  `string` and `List<T>` are owned here (Q-W1B-6). Message "`{0}` holds a reference and cannot be a channel item";
  page rewritten; case `diag/channel-borrowed-item` (span, `Untrusted<ReadOnlySpan<u8>>`, tuple; string and list
  clean). Break test: call removed -> case fails. Selectors: diag 1042/1042, typed 18/18, run 422 + 3 pending,
  `src/semantics` 453/453.
- T159 half done (559baab0c and the next commit): `CancelSource` added to `isUniqueHandle` (conversions.byn), so
  `let s2 = src` reports BYN2780 (`diag/cancel-source-copied`); `scope(cancel: src)` is not a copy. The
  `builtins-027.test.byn` assertion `!t9IsUnique(cancelSource)` flipped. **Blocked:** `src.share()` does not exist
  and needs `builtins.byn` (session C), Q-W1B-7; left unticked. Break test: kind removed -> case fails. Selectors:
  diag 1043/1043, typed 18/18, run 422 + 3 pending, parse 935/935, `src/semantics` 453/453.
- T160 done (d5e8993d9 and the next commit): `parseSpawnBlock` (exprs.byn) takes `spawn` followed by `{` on the same
  line, parses the block, reports BYN1085 (`// target: 19xx input form`, an error, not an input form) at it, and
  gives a fix-it to `spawn <call>` when the block is one call statement; the operand becomes an error expression.
  `spawn` then a line break is unchanged (`atSpawn`). Page `BYN1085.md`; case `diag/spawn-block-operand`. Break test:
  dispatch removed -> case fails. Selectors: diag 1044/1044, typed 18/18, run 422 + 3 pending, `src/parser` 68/68,
  `src/semantics` 453/453, parse 934/935: **`parse/SelfhostParserTests/CodesMatchDiagnosticCodes` fails** (71 codes,
  not 70) until the driver change of Q-W1B-8.
- T96, T97 done (b705a4e1e, 05f95dcc8): \`bindContext\` takes \`io:\` and checks its value against \`Io\` (BYN2202 on
  another type), then drops it (Q-W1B-9); BYN6007's message ends "\`console\`, \`log\` or \`io\`", page updated; case
  \`diag/provide-unknown-handler\` (new), \`diag/unknown-handler\` re-recorded for the message. Two in-source tests held the
  old message (\`binder2-t29.test.byn\`, \`binder3-t29.test.byn\`: one string each). Break test: \`io\` test renamed -> case
  fails. Selectors: diag 1045/1045, typed 18/18, run 422 + 3 pending, \`src/semantics\` 453/453.
- Not run here: the full \`scripts/test.sh\` (CLI parity, script tests, runtime C tests), Windows, mutation, ddc.
  \`gen-driver-files.sh --check\` will flag \`diagdocs.byn\` (new pages BYN1085, BYN6014; changed BYN3217, BYN6007).
- DONE 42c7cf1c5

## Questions

- **Q-W1B-1 (T42).** R8b/R10 say child operations have `process` and reads/writes suspend. `take*` and
  `ChildStdin.close` neither read nor write, so they got `process` only, not `suspend`. If close should count as a
  suspend point (it may wait for the pipe), add `suspend` to that line of `t23Builtin`.
- **Q-W1B-2 (T161).** The task asks for a *note*. A `Diag` with `isNote` counts as an error in `compile.byn`
  `t11HasErrors` (not in my scope), so BYN6014 is a warning (`isWarning` in `codes.byn`). Make it a real note when
  `t11HasErrors` skips `isNote`.
- **Q-W1B-3 (all pages).** Explain pages are embedded in `src/driver/diagdocs.byn` (held by session C). I add only the
  `docs/diagnostics/*.md` pages; the main session runs `bash scripts/selfhost/gen-driver-files.sh --write` at merge.
- **Q-W1B-4 (codes).** New codes taken from the ranges on this branch: BYN6014 (T161). Sessions A and C may take the
  same next code; renumber at merge if they collide.
- **Q-W1B-5 (T50).** `spawnCalls` (binder2.byn, held by A) records only `let x = spawn …` and a bare `spawn`; an
  assigned (`t = spawn …`) or returned spawn is missing, so the borrow check skipped it. `region2.byn` now also takes a
  call under a `Task<T>` conversion as a spawn. Binder2 recording every spawn would make the second test redundant.
- **Q-W1B-6 (T90).** "Holds a borrowed reference" read as `isBorrow` (types.byn) through fields, elements and
  `Untrusted` (so T164's chunk-on-a-channel case already reports). `string` and `List<T>` are not borrows to
  `isBorrow`, though region analysis (`mayBorrow`) treats them as possibly arena-backed; R2 has the runtime keep a
  child's sent values out of its arena (T68). Checked only at `Channel<T>.open`, where `T` is fixed; a
  `Sender<Span<u8>>` parameter alone is not reported (no channel can produce one).
- **Q-W1B-7 (T159, needs `builtins.byn`).** `CancelSource.share()` is missing: `t9Member`'s `.cancelSource` case
  (builtins.byn:878) needs `case "share": return T9Member { kind: .cancelSourceShare, returns:
  builtinType(.cancelSource) }` (read-only `this`), a `cancelSourceShare` in `BuiltinFunction` (symbols.byn), and the
  emitter's lowering (T81, atomic count). With it, add `let s3 = src.share()` to `diag/cancel-source-copied` (no
  report) and tick T159.
- **Q-W1B-8 (T160, needs `src/driver`).** `goldenProgramCodes` (src/driver/goldenprograms.byn:1787) skips the codes
  added after the C# reference (BYN1081-BYN1084) before counting 70. Add `|| line.startsWith("BYN1085\t")` to `post`
  (and the comment above it); until then `parse/SelfhostParserTests/CodesMatchDiagnosticCodes` fails on this branch.
- **Q-W1B-9 (T96).** The bound tree has no place for the \`io:\` value (\`BContext\` holds only \`allocator\`; \`ctx.byn\` is
  A's), so it is type-checked and dropped and the block runs on the enclosing \`Io\` until T95/T98 lower it. The
  emitter needs it kept: a \`BContext.io: BExpr = -1\` (bound.byn) or a \`Ctx\` map keyed like \`scopeBodies\`.
  Seen while writing the case, not fixed (\`builtins.byn\`/\`express2.byn\`): \`Io.Blocking()\` and \`Io.Simulated()\` report
  BYN2220 "\`Io\` cannot be called" in any expression; \`Io.Evented(workers: 1)\` binds. The case uses only \`Evented\`.
