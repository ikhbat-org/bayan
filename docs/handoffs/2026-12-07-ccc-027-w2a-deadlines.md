# Handoff to a cloud session (ccc): spec 027 wave 2 A, deadlines, `Fiber` and `shield` (T71–T79)
Status: open
Release: 0.5.0
Sources: docs/specs/027-concurrency/027-tasks.md (T70–T79), docs/handoffs/2026-12-04-ccc-027-t70-runtime.md (how T70,
the runtime deadlines and `Fiber`, was built), docs/handoffs/2026-12-06-ccc-027-w1a-scope.md (*Status*: the scope and
cancel lowering this wave builds on)

Written 2026-12-07 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/027-w2a-deadlines-ccc`, cut from `feat/027-effects` at the commit that adds this file (wave 1 A, B and C are
merged there). One other session works at the same time on `feat/027-w2b-cancel-channels-ccc` (T81–T89, `CancelSource`
and channels); the scope below keeps you apart from it as far as possible. Read `AGENTS.md` first, then this file, then
`docs/specs/027-concurrency/027-spec.md` (R5, R7, R8), `027-plan.md` (*Emitter*, *Runtime*), `docs/memory-leaks.md`,
and the T70 handoff's *Status*.

The main session cannot see your screen. It only reads what you push to this branch. Push early and often.

## Outcome wanted

`scope(timeout:)`, `scope(until:)`, `Fiber.yieldNow()`, `Fiber.sleep(for:)` and `shield` (explicit, and the implicit
grace around `defer` bodies that reach a `suspend` call) lower to the T70 runtime and behave as R5, R7 and R8 state.
T71–T79 ticked in `027-tasks.md`, each with its `run/` cases passing, or written up under *Questions* with the
conservative option taken.

## Protocol

1. **First push within 15 minutes:** a `docs: ccc started` commit touching *Status* below;
   `git push origin feat/027-w2a-deadlines-ccc`.
2. **After each task:** commit, update *Status* (done/blocked, what ran and its counts, the break test), push.
3. **Blocked or a spec gap:** write it under *Questions* (the most conservative option you took meanwhile), push, go on.
   Nobody is watching live. Do not invent behaviour the spec does not state.
4. **Finished:** last line of *Status* is `DONE <short sha>`; push. The main session runs the full suite and Windows,
   reviews and lands the branch. No PR, no merge, no other branch.
5. Follow-up messages from the main session may arrive in this conversation; treat them as instructions from the same
   owner-run session that wrote this file.

## Rules

- Commits: Conventional prefixes, no AI attribution lines, no `Co-Authored-By`.
- **Source, `.byn` cases and expected files in separate commits.** Expected files come from `BAYAN_UPDATE=1`, never
  typed; the expected-files commit names the source commit it follows from. Install `scripts/ci/pre-commit.sh` as
  `.git/hooks/pre-commit` (a two-line wrapper that `cd`s to the top of the work tree and runs it); check with
  `bash scripts/ci/freeze-check.sh` before each push.
- Timing cases: assert bounds, never exact times (T72: no earlier than 50 ms and before 500 ms). Keep every case under
  2 s wall time; CI runners are slow.
- Order: T71, then T72–T75; T76, then T77–T79. T76 needs T71's lowering.
- A panic unwind arms no grace (T76). Each `defer` gets its own grace; the grace arms only while a cancel is pending.
- No `in` parameter modifier in new code (spec §10).
- **Scope (yours):** `src/emitter/lowerstmt.byn` (the `scope` arguments `timeout:`/`until:`, `shield`, the `defer`
  wrap), `src/emitter/lowerexpr.byn` (`Fiber.*` calls), `runtime/bayan-rt.c`/`.h` only where T76 needs the grace hook,
  `src/driver/runtime.byn` (regenerate with `bash scripts/selfhost/gen-driver-files.sh --write`, never hand-edit), the
  `tests/cases/run/` cases T72–T75 and T77–T79 name, the T71–T79 ticks in `027-tasks.md`, one entry in
  `docs/bayan-progress-log.md`.
- **Not yours:** `CancelSource`, `scope(cancel:)`, channels (wave 2 B owns them; if you both touch the same function in
  `lowerstmt.byn`, keep your change in a helper of its own so the merge is a one-line conflict), T158 (needs both
  branches; wave 3), stdin, children, `Io.Blocking`/`Io.Simulated` (T93–T101), `src/semantics/**`.
- Never force-push, delete a branch, or push to `dev`/`main`. Main thread only: no subagents.

## How to build and test

1. `bash scripts/bootstrap-build.sh --out tmp/ccc` builds `tmp/ccc/bayan-stage1`; `export BAYAN_EXE=$PWD/tmp/ccc/bayan-stage1`.
2. After every change: `tmp/ccc/bayan-stage1 test tests/cases --only 'run/'`, `bash runtime/tests/run.sh` when the
   runtime moved, and the emitter selectors your change touches (`--only 'emit-c/'`).
3. New cases: write the `.byn`, commit it, then `BAYAN_UPDATE=1 tmp/ccc/bayan-stage1 test tests/cases --only
   'run/<case>'`, read the expected files, commit them separately.
4. Break test per task: break the lowering (drop the deadline arm, skip the shield wrap), see the task's case fail,
   `git checkout -- <file>`. Make the break change the file's length. Record it in *Status*.
5. You run Linux only; list Windows and macOS as "not run here" in *Status*.

## Status

- 2026-12-07 brief written; waiting for the session to start.
- 2026-12-07 ccc started: reading the spec, plan, T70 and w1a handoffs; building the stage1.
- T71 source in 58eaa4bf4 (`timeout:`/`until:` spilled before `byn_scope_open`, armed after it; `Fiber.*` were already
  lowered by T55/T67); cases and expected files follow. Explicit `shield` blocked (*Questions* 1).

## Questions

1. **Explicit `shield` cannot be lowered without a semantics change (blocks T77, and T78's `shield-nested`).**
   `binder2.byn` binds `shield(timeout: d) { … }` as `let _ = bindScopeOptions(…, shield: true)` followed by a plain
   `bindBody`: the bound `timeout:` value is dropped and nothing marks the block as a shield (`bound.byn` records its
   syntax as `.errorStmt`), so the emitter sees an ordinary block. `src/semantics/**` is not this branch's. Proposed
   (for the main session or a semantics owner): in the `.shieldStmt` arm, keep the options and record
   `c.shieldOptions[declKey(b.file, at: nodeSpan(in c, for: body).start)] = options` (a `Map<i64, ScopeOptions>` beside
   `c.scopeOptions`, `timeout` -1 when not given). Conservative meanwhile: explicit `shield` lowers as today (a plain
   block), the runtime shield frame (T76) is written for both kinds, and only the implicit `defer` shield is lowered.
