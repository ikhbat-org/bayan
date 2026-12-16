# Handoff to a cloud session (ccc): spec 027 wave 2 A, deadlines, `Fiber` and `shield` (T71–T79)
Status: open
Release: unscheduled (planned for 0.5.0)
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
- T71–T75 done (source 58eaa4bf4, cases 168125a3d, expected ee7938c91): `timeout:` → `byn_scope_timeout`, `until:` →
  `bynh_scope_until` (the time left on the uptime clock, armed from now on the scheduler's clock: *Questions* 3); the
  `DeadlineError.exceeded` code is looked up in the builtin module (`t71DeadlineCode`). The scope lowering lives in
  `src/emitter/lowerfiber.byn` (not `lowerstmt.byn` as the brief says); T71's change is two helpers there plus two
  `LFiberOp`s and their C. New: `run/scope-timeout`, `scope-until`, `scope-timeout-zero`, `scope-until-past`,
  `scope-timeout-and-until`, `scope-failure-beats-timeout`, `fiber-yield-interleave`, `fiber-sleep` (bounds only,
  each under 250 ms).
- T76 runtime done (27c217a25, regen f3853dfa1): `byn_shield` frames on the fiber (`byn_shield_enter`/`_exit`); a cancel
  of a scope around an active shield is held, not delivered; a `defer` shield arms its grace only once it holds a
  cancel (full grace for one arriving mid-body); at the limit the shield and those inside it stop holding, the held
  cancel goes on and the region is canceled; a nested shield's limit is capped by the enclosing armed ones; a panic
  (`byn_panic_raise`) drops every shield of the fiber with no grace, the held cancel pending again. Scopes opened
  inside a shield are deeper than its region (`byn_fiber_depth`). Driver `runtime/tests/fiber-shield.c` (pending,
  mid-cancel, grace expiry with the next defer's own grace, no cancel, explicit cancel and timeout, nested, zero,
  scope inside a shield). `runtime/tests/run.sh`: 36 ok, 0 failed, 15 skipped; ASan+UBSan same output.
- T76 lowering, `defer` half (e9695c92a): a `defer` body (every form but `defer panicking`) is lowered captured; if it
  took a cancel point (it reaches a suspend call) it is wrapped in `byn_shield_enter(…, 5 s, true)` / `byn_shield_exit`,
  its cancel points running its own blocks' cleanups and jumping to the exit; any other body emits exactly as before.
  `defer panicking` handlers stay unshielded (a panic arms no grace). Explicit `shield` not lowered (*Questions* 1), so
  T76 stays unticked.
- T78 half: `run/defer-shield-mid-cancel` (cases ae32dce3b, expected 4a910123f). Changed by T76, as their comments
  foresaw: `run/cancel-defer-spawn` (`joined 7`), `run/join-failing-canceled-zero` (`defer 1: 107`).
  `emit/run-c.sha256` (c8a379d18): 11 new lines; 5 existing lines change, each a case whose `defer`
  body suspends (`cancel-defer-shield`, `cancel-defer-spawn`, `join-failing-canceled-zero`,
  `scope-child-failed-canceled`, `scope-return-drops-failure`); no other line changes.
- T77, T78 `shield-nested`: blocked (*Questions* 1). T79: no `run/` case (*Questions* 2); its behaviour is
  `fiber-shield.c`'s `grace-expires` line.
- Selectors (Linux x86-64): `run/` 451 passed + 3 pending, 0 failed; `emit/` 1/1; `emit-c/` 7797/7797; `src/emitter` 567/567;
  `gen-driver-files.sh --check` clean. Break test (one build): without
  the `t71ArmDeadlines` call `scope-timeout`/`scope-until` run the child to its end (`under 500 ms false`); with
  `t55NeedsCheck` back to no check in any `defer` body, `defer-shield-mid-cancel` prints `defer middle, canceled true`;
  restored. Windows and macOS: not run here.
- Progress-log entry added. Not run: full suite, Windows, macOS, mutation runs.
- DONE b679522c8

## Questions

1. **Explicit `shield` cannot be lowered without a semantics change (blocks T77, and T78's `shield-nested`).**
   `binder2.byn` binds `shield(timeout: d) { … }` as `let _ = bindScopeOptions(…, shield: true)` followed by a plain
   `bindBody`: the bound `timeout:` value is dropped and nothing marks the block as a shield (`bound.byn` records its
   syntax as `.errorStmt`), so the emitter sees an ordinary block. `src/semantics/**` is not this branch's. Proposed
   (for the main session or a semantics owner): in the `.shieldStmt` arm, keep the options and record
   `c.shieldOptions[declKey(b.file, at: nodeSpan(in c, for: body).start)] = options` (a `Map<i64, ScopeOptions>` beside
   `c.scopeOptions`, `timeout` -1 when not given). Conservative meanwhile: explicit `shield` lowers as today (a plain
   block), the runtime shield frame (T76) is written for both kinds, and only the implicit `defer` shield is lowered.
2. **T79's `run/defer-shield-grace-expires` cannot meet the 2 s case limit.** The implicit grace is fixed at 5 s (R7:
   "default 5 s", with no syntax to change it), so a case that lets it run out takes over 5 s of real time, and no
   Bayān program can reach the scheduler's clock hook before `Io.Simulated` (T93–T101). Conservative: no `run/` case;
   the behaviour (the rest of the body abandoned at 5 s, the next `defer` runs with its own full grace) is checked on
   the fake clock by `runtime/tests/fiber-shield.c` (`grace-expires`). The case can be written over `Io.Simulated`
   once it lowers.
3. **`until:` and the scheduler's clock.** An `Uptime` is read from the uptime clock (`CLOCK_BOOTTIME`), the scheduler's
   deadlines from `byn_io_monotonic_nanos`; `until: t` therefore arms the time left, `t - byn_uptime_now()`, from the
   scheduler's now. The two clocks differ only across a system suspend. Under `Io.Simulated` (spec: "`Uptime.now()`,
   deadlines and `Fiber.sleep` read its virtual clock") `bynh_scope_until` must read the same virtual clock; left to
   T93–T101.
4. **Nested shield holding** (runtime choice, not in the spec text): a cancel is held by the *outermost* active shield
   it is outside of, so a `defer` shield inside an explicit shield arms no grace of its own for a cancel the explicit
   shield already holds; when the explicit shield's limit passes, both stop holding at once. A `defer` body running
   during the unwind of an expired shield's region gets its own grace (R7's "the next `defer` runs with its own").
   When an explicit shield expires while an enclosing active shield holds the outer cancel, its exit returns 0 (no
   `DeadlineError`; the cancel stays delayed by the enclosing shield).
