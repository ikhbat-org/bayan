# Handoff to a cloud session (ccc): spec 027 wave 2 B, `CancelSource` and channels (T81–T84, T159, T86–T89)
Status: open
Release: 0.5.0
Sources: docs/specs/027-concurrency/027-tasks.md (T80–T89, T159), docs/handoffs/2026-12-06-ccc-027-w1a-scope.md
(*Status*: the scope, spawn and cancel lowering this wave builds on, and the w1a-fix4 `t68Writable` fix T87 guards)

Written 2026-12-07 by the main session on the owner's Mac. You are a Claude Code cloud session on branch
`feat/027-w2b-cancel-channels-ccc`, cut from `feat/027-effects` at the commit that adds this file (wave 1 A, B and C
are merged there; the runtime cancel cell T80 and runtime channels T85 are done). One other session works at the same
time on `feat/027-w2a-deadlines-ccc` (T71–T79, deadlines, `Fiber`, `shield`); the scope below keeps you apart from it as
far as possible. Read `AGENTS.md` first, then this file, then `docs/specs/027-concurrency/027-spec.md` (R6b, R9, D2,
D5, D8), `027-plan.md` (*Emitter*, *Runtime*), `docs/memory-leaks.md`, and the w1a handoff's *Status*.

The main session cannot see your screen. It only reads what you push to this branch. Push early and often.

## Outcome wanted

`CancelSource()`, `share()`, `cancel()`, `isCanceled` and `scope(cancel:)` lower to the T80 cancel cell; `Channel<T>`,
`Sender<T>`, `send`, `receive`, `close()` and `share()` lower to the T85 runtime channel, with `receive` relocating the
item into the receiver's allocator (D8). T81–T84, T159 and T86–T89 ticked in `027-tasks.md`, each with its cases
passing, or written up under *Questions* with the conservative option taken.

## Protocol

1. **First push within 15 minutes:** a `docs: ccc started` commit touching *Status* below;
   `git push origin feat/027-w2b-cancel-channels-ccc`.
2. **After each task:** commit, update *Status* (done/blocked, what ran and its counts, the break test), push.
3. **Blocked or a spec gap:** write it under *Questions* (the most conservative option you took meanwhile), push, go on.
   Nobody is watching live. Do not invent behaviour the spec does not state.
4. **Finished:** last line of *Status* is `DONE <short sha>`; push. The main session runs the full suite, ASan and
   Windows, reviews and lands the branch. No PR, no merge, no other branch.
5. Follow-up messages from the main session may arrive in this conversation; treat them as instructions from the same
   owner-run session that wrote this file.

## Rules

- Commits: Conventional prefixes, no AI attribution lines, no `Co-Authored-By`.
- **Source, `.byn` cases and expected files in separate commits.** Expected files come from `BAYAN_UPDATE=1`, never
  typed; the expected-files commit names the source commit it follows from. Install `scripts/ci/pre-commit.sh` as
  `.git/hooks/pre-commit` (a two-line wrapper that `cd`s to the top of the work tree and runs it); check with
  `bash scripts/ci/freeze-check.sh` before each push.
- `CancelSource` is `unique`; a second handle comes only from `share()` over the atomic count (Needs decision 1
  answered (a), owner 2026-12-04, L16). A child holding one keeps its arena (T81).
- T87's third bullet is a memory regression (`run/spawn-channel-send-parent-memory`): run it under ASan
  (`BAYAN_CC_FLAGS` or the runner's ASan switch; find it with `grep -rn asan scripts/test.sh src/driver/`), and say in
  *Status* which command you used.
- Order: T159 (semantics only) any time; T81, then T82–T84; T86, then T87–T89.
- No `in` parameter modifier in new code (spec §10).
- **Scope (yours):** `src/emitter/lowerexpr.byn` and `src/emitter/lowerstmt.byn` (the `cancel:` argument, `CancelSource`
  and channel calls), `src/emitter/cprint/expr.byn` (channels), `src/semantics/conversions.byn` (`isUnique`, T159 only),
  `runtime/bayan-rt.c`/`.h` only for a bug the cases expose in T80/T85 (say so in *Status*), `src/driver/runtime.byn`
  (regenerate with `bash scripts/selfhost/gen-driver-files.sh --write`, never hand-edit), the cases T82–T84, T159 and
  T87–T89 name, the ticks in `027-tasks.md`, one entry in `docs/bayan-progress-log.md`.
- **Not yours:** `timeout:`/`until:`, `Fiber.*`, `shield` (wave 2 A owns them; if you both touch the same function in
  `lowerstmt.byn`, keep your change in a helper of its own so the merge is a one-line conflict), T158 (needs both
  branches; wave 3), `Io.Blocking`/`Io.Simulated` (T93–T101), stdin, children.
- Never force-push, delete a branch, or push to `dev`/`main`. Main thread only: no subagents.

## How to build and test

1. `bash scripts/bootstrap-build.sh --out tmp/ccc` builds `tmp/ccc/bayan-stage1`; `export BAYAN_EXE=$PWD/tmp/ccc/bayan-stage1`.
2. After every change: `tmp/ccc/bayan-stage1 test tests/cases --only 'run/'`, `--only 'diag/'` for T159,
   `bash runtime/tests/run.sh` when the runtime moved, and the emitter selectors your change touches (`--only 'emit-c/'`).
3. New cases: write the `.byn`, commit it, then `BAYAN_UPDATE=1 tmp/ccc/bayan-stage1 test tests/cases --only
   '<kind>/<case>'`, read the expected files, commit them separately. A new `diag/` case needs no new code here
   (BYN2780 exists); check it is listed in `DIAGNOSTICS.md` (`bash scripts/docs/gen-diagnostics.sh --write`).
4. Break test per task: break the lowering (skip the relocation in `receive`, drop the `cancel:` attach), see the
   task's case fail, `git checkout -- <file>`. Make the break change the file's length. Record it in *Status*.
5. You run Linux only; list Windows and macOS as "not run here" in *Status*.

## Status

- 2026-12-07 brief written; waiting for the session to start.
- 2026-12-07 ccc started on `feat/027-w2b-cancel-channels-ccc` (Linux); building stage1, reading spec/plan.
- T159 done (e64974b9c, case 4d873388e): `CancelSource.share()` is a member (`.cancelSourceShare`,
  `src/semantics/builtins.byn`, `symbols.byn`); `diag/cancel-source-copied` gained a `share()` function with no report,
  its `.diag` unchanged. Break: dropping the `share` member makes the case fail with BYN2003.
- T81 done (e64974b9c): `CancelSource` is `byn_cancel_cell*` on the runtime heap with an atomic handle count (runtime:
  `byn_cancel_source_new/share/drop`, see *Questions* W2B-1); `scope(cancel: src)` takes a handle of its own
  (`byn_sN_cell`), attaches it after the open and drops it after every `byn_scope_exit`. A child holding one keeps its
  arena (`t68Writable` false for `CancelSource`; `t68Shape` 0, so a returned one moves its pointer). Handle drops: a
  local, a `move` parameter or an owning `switch move` binding of `CancelSource`/`Sender<T>`/`Receiver<T>` drops at its
  block's end on every exit; `move x`, `return x` and `close()` clear the local first. Break: skipping the attach
  (`return if source != -1` in `t81LowerAttach`) fails all 5 `run/cancel-source-*`.
- T82, T83, T84 done (cases 4d873388e, expected 50a7d82b5): `run/cancel-source-two-scopes`, `cancel-source-after`,
  `cancel-source-outer-and-inner`, `cancel-source-attached-twice`, `cancel-source-returned-from-child`.
- T86 done (e64974b9c): `Sender<T>`/`Receiver<T>` are `byn_channel*`; `send` relocates the item into a fresh arena held
  in the slot (`bynh_slot_<T>`, only for items with heap buffers), `receive` relocates it into `context.allocator` and
  frees the arena; the receiver's drop frees buffered slots' arenas. Break: `r.value = s.v;` in place of the relocation
  in `t86Receive` passes plain but fails `run/spawn-channel-send-parent-memory` under ASan (crash, no stdout).
- T87, T88, T89 done (cases 4d873388e, expected 50a7d82b5): `run/channel-three-senders`, `channel-closed`,
  `spawn-channel-send-parent-memory`, `channel-cancel-parked`, `channel-sender-close`, `channel-streaming-bounded`,
  `channel-capacity-dynamic-trap`. Break (drops): skipping the `move` parameter drop fails `channel-three-senders`
  (`receive` never sees `null`).
- ASan: all 12 new cases pass with `tmp/asan.sh tmp/ccc/bayan-new test tests/cases --only '<selector>'`, where
  `tmp/asan.sh` sets `BAYAN_CC=scripts/hardening/cc-wrap.sh`, `HARDEN_CFLAGS="-fsanitize=address,undefined
  -fno-omit-frame-pointer -g"`, `BAYAN_CACHE=tmp/asan-cache`, `ASAN_OPTIONS=detect_leaks=0`. Leak check is off because
  every program, existing ones too (`run/scope-join-string`), leaks the 16 bytes of `byn_args` (`bayan-rt.c:2769`);
  with leaks on, the new cases report that leak and nothing else.
- Runs (Linux, `tmp/ccc/bayan-new` built from e64974b9c by stage1): `run/` 454 passed, 3 pending; `diag/` 1064;
  `bash runtime/tests/run.sh` 35 ok, 0 failed, 15 skipped; test blocks `src/emitter` 567, `src/semantics` 453.
  Windows and macOS not run here.
