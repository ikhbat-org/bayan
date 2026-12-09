# 027 decision 7B: an early exit from a `scope` keeps a child's failure (wp1 writer, 2026-12-08)
Release: unscheduled (planned for 0.5.0)
Status: merged into feat/027-effects 2026-12-08 after review round 3 (0 HIGH/0 MEDIUM; round-2 MEDIUM fixed in 906260dac1); bootstrap regenerated on Linux at merge. DONE
Sources: owner decisions sheet 2026-12-08 item 7B; docs/bayan-spec.md §13 (line ~1764: "Leaving the block early cancels
its unfinished children and waits for all of them")

Branch: `fix/027-7b-early-exit-failure` (this worktree, off feat/027-effects 9a6cf66639). Commit on it; do not push, do
not merge, do not touch other branches. Git here has no network remote. Read `AGENTS.md` first.
Source, tests and expected files go in separate commits (the pre-commit hook enforces it; expected files alone).

## The bug
    Report check() uses io, suspend fails NetError {
        scope {
            spawn verifyRemote()     // fails NetError.timeout
            return cached
        }
    }
Today `check()` returns `cached` and the child's failure vanishes. Decision 7B: it must not vanish. When a `return`,
`break` or `continue` leaves a `scope` and a child failed, the scope fails with the first child failure, exactly as
the normal exit does (`t56LowerScope`, `src/emitter/lowerfiber.byn:~100-160`, the `scope_ok` path after the
`.scopeExit` with `status`): the function returns that error after running the remaining outer cleanups, and the
`return` value is discarded (free it if it owns memory, as other error returns do).

## Where
- `src/emitter/lower.byn:~997` `case .exitScope(let span, let slot)` in the cleanup emitter emits an `LFiber .scopeExit`
  with no `status`, so `src/emitter/cprint/fiber.byn:~54` prints `(void)byn_scope_exit(&scope, true)` and drops the
  payload.
- `src/emitter/lowerfiber.byn:~70-80` (`t55CancelPoint`) passes `inner.status` and jumps to `inner.done`, where the
  normal-exit failure check runs; that path already works and must keep working.
- Copy the normal exit's failure lowering (`.scopeError`, `emitCleanups(at: 0, for: error)`, `LReturnError`) instead
  of inventing a path. The `.exitScope` cleanup knows only `span` and `slot`; find the scope's status temp through
  `l.fiberScopes` (match on `slot`) or carry it in the cleanup enum — pick the smaller change.
- Only when the function `hasFails`. A function that cannot fail keeps today's drop (as its normal exit does).
- Failure exits are out of scope: when the body itself fails (`try`, error return) while children also failed, keep
  today's behaviour (the body's own error), and add one line under `## Questions` in this file saying so.
- A cancel unwind (`l.canceling`) keeps today's behaviour.

## Tests (run/ cases; `*.test.byn` if timing matters, so it runs on the virtual clock)
1. `return` out of a scope whose spawned child fails: the caller sees the child's error, and the value is not
   returned.
2. `break` out of a `for` loop around a scope (or out of a loop inside a scope, whichever leaves the scope) with a
   failing child: the function fails with the child's error.
3. `return` with no child failure still returns the value (regression guard).
4. A child that fails after the early exit started (it was canceled while sleeping and then failed, or it fails in its
   own cleanup), if the runtime records that as the scope's failure; otherwise skip this one and say why.
5. A function without `fails` that returns early from a scope with a failing child: today's behaviour stays (check what
   it is and pin it).
Expected output comes from running the compiler (`BAYAN_UPDATE=1 bayan test tests/cases --only 'run/<case>'`), checked
by hand against the rule above. Break-test each: revert the emitter change (an edit that changes the file length), see
the case fail, `git checkout --` the file.

## Also
- Spec §13 near line 1764: one sentence: leaving a `scope` early with `return`, `break` or `continue` still fails with
  the first child failure.
- `docs/specs/027-concurrency/027-tasks.md`: add a ticked task line at the end of the list for 7B (next free T number),
  naming the cases.
- `emit-c` and `emit/run-c.sha256` goldens that change because every early scope exit now prints a status: regenerate
  with `BAYAN_UPDATE=1` for the affected selectors and check the diff is only the new status lines. Expected files in
  their own commit.
- `bootstrap/bayan.c` regen in its own commit: `S0=$(PINNED_BAYAN_REF=9a6cf66639 bash scripts/pinned-bayan.sh)`, then
  `"$S0" build --package src -o tmp/bootstrap/stage1/bayan src/driver`, then
  `tmp/bootstrap/stage1/bayan build --emit-c --mode safe --package src src/driver > tmp/bootstrap/stage1/bayan.c`,
  copy it to `bootstrap/bayan.c` and `runtime/bayan-rt.{c,h}` to `bootstrap/`.

## Host notes (wp1, Windows, Git Bash)
Run shell work under Git Bash (`C:\home\apps\Git\bin\bash.exe`) and `unset CC` first (the user environment points CC at a
removed compiler; `scripts/bootstrap-build.sh` then picks cc or zig). A driver with your `src/` changes:
`S0=$(PINNED_BAYAN_REF=9a6cf66639 bash scripts/pinned-bayan.sh)` then
`"$S0" build --package src -o tmp/bootstrap/stage1/bayan src/driver`; set `BAYAN_EXE` to it for `bayan test`.

## Tests to run (Windows host; touched selectors only)
`bayan test tests/cases --only 'run/<each new case>'`, the `emit-c/` and `emit/` selectors you regenerated, and
`bayan test --package src src/emitter` if it has test blocks. No full suite; the dispatcher runs it on Linux.

## Done when
The rule holds in every new case, every case fails on its break, touched selectors pass, spec line and task line
committed, bootstrap regenerated. End this file's Status line with `DONE <short sha>` and commit it as
`docs/handoffs/2026-12-08-wp1-7b-early-exit.md` (copy this file there as your first commit). If a step cannot be done
as written, write why under `## Blocked`, commit, and end.

## Questions
- A body failure (`try`, error return) while children also failed keeps the body's own error (unchanged).
- Test 4 (failure after the early exit began) skipped: the runtime records only the first failure, and a child canceled
  by the exit that then fails keeps no payload (`scope-child-failed-canceled`), so it never reaches the scope.
- Test 5 skipped: a function without `fails` cannot `spawn` a failing child (BYN2603 `NetError` not in the `fails`
  clause), so there is no behaviour to pin.
- `emit/run-c.sha256` also gained two lines for cases missing from it before (`defer-shield-grace-expires`,
  `evented-deadlock-panic`); `emit-c/` has no scope input, so it was not regenerated (the full selector exceeds the
  10-minute limit on this host).
- Break test: `&& l.fn < 0` on the hasFails condition failed `scope-early-return-fails`, `scope-early-break-fails` and
  `scope-return-drops-failure`; `scope-early-return-ok` is a guard and passes either way.
- `bayan test --package src src/emitter`: 567 passed. `scope-return-drops-failure` now prints `returned -1` (it
  encoded the old drop).
- A `timeout:`/`until:` deadline that fires before the early exit turns `return v` into `DeadlineError.exceeded` (the failure slot carries the deadline code); code left as is; spec §13 names only child failures (review rv-027-7b LOW 3).

## Round 2 (review rv-027-7b round 1)
- HIGH 1: `t169EarlyScopeExit` (renamed from `t94…`) now runs the cancel point on `.canceled` status first, with the exiting scope's `fiberScopes`/`scopes` entries removed as in the normal exit, then the failure check. New case `run/scope-early-return-nested-cancel` prints `result -1`.
- MEDIUM 2: `lowerReturn` copies a returned handle (`Sender`/`Receiver`/`CancelSource`) into a temp and sets `LCtx.returnTemp` during the cleanups; the failure path drops it (`t81Drop`). I did not defer evaluating the value. Owned non-handle memory is arena-managed and not freed here. Case `run/scope-return-handle-fails` (receiver sees the close: `caught`, `receiver done`).
- LOW: added `scope-early-continue-fails`, `scope-early-return-defer-order` (inner defer, outer defer, once); `scope-return-drops-failure` renamed `scope-return-keeps-failure`; `emit/run-c.sha256` regenerated (also changed `cancel-source-return`, `l060-nested-scopes`).
- Results: `run/scope-` 27 passed, `run/l060-` 2 passed, `run/cancel-source` 5 passed, `emit/` passed, `bayan test --package src src/emitter` 567 passed.
- Break tests: removing the cancel point failed `scope-early-return-nested-cancel`; disabling the drop failed `scope-return-handle-fails` (the handle case needs the drop; both fail with a missing `.exitcode` = panic/deadlock).
- Bootstrap not regenerated (per brief).
