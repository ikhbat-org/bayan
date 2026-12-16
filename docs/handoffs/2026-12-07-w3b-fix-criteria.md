# w3b fix criteria (review of 22c9da68df..accec9f293, 2026-12-07)
Status: done
Release: unscheduled (planned for 0.5.0)
Sources: docs/handoffs/2026-12-07-ccc-027-w3b.md

Verdict: 0 HIGH, 3 MEDIUM, 3 LOW. Fix the three MEDIUMs on `feat/027-w3b`; the LOWs go to `work/todo.md` at merge.
Source, tests and expected files in separate commits. Run only the touched selectors and `bash runtime/tests/run.sh`.

1. MEDIUM `src/emitter/cprint/expr.byn:450-453`, `:534-552`, `src/emitter/cprint/child.byn`: the suspending builtins
   `Io.start`, `wait`, `readLine`, `write`, `read(to:)`, `Io.stdin.readLine` never set `cc.runsFibers` (`send`/`receive`
   do, `channel.byn:113`; `yieldNow`/`sleep` do, `expr.byn:439,442`). A program whose only suspend points are child or
   stdin calls does not run `main` as an `Io.Evented` fiber, and its `test` blocks do not run under `Io.Simulated`, so
   T120's refusal (`bayan-rt.c:6556`) never fires and a test that calls `Io.start("rm", …)` starts the process.
   Fixed when: each of those builtins sets `cc.runsFibers`; `simulated-start-refused.test` and
   `stdin-readline-simulated.test` drop their workaround `spawn` and still pass; reverting the fix makes them fail.
2. MEDIUM `tests/cases/run/child-*.byn`: none uses `spawn`/`scope`, so all run on the `Io.Blocking` waitpid/poll path;
   the `Io.Evented` drop (`byn_sched_child_wait_until`, park, `byn_sched_child_forget`) has no case, and no Evented case
   drops an unwaited child. Fixed when: `run/` cases run inside `scope { spawn … }` for (a) dropping an unwaited
   running child (killed and reaped, no zombie), (b) a cancel arriving while that drop is parked, (c) `wait` after
   split handles; each fails when the Evented drop path is broken (break-test: skip `byn_sched_child_forget`).
3. MEDIUM `src/semantics/builtins.byn:912-947` (childRead / childReaderRead): chunk reads into
   `Untrusted(stackalloc …)` work, but `isBorrow` ignores `.untrusted` (T163), so BYN3004 (chunk kept across the next
   read) and BYN3217 (chunk sent on a `Channel`) do not fire: a dangling stack pointer with no diagnostic.
   Fixed when: T163 lands in this branch (`isBorrow` sees through `Untrusted<Span<…>>`) with `diag/` cases for BYN3004
   and BYN3217 on a chunk, or, if T163 cannot land here, shape (c) `read(to: Untrusted<Span<u8>>)` is rejected with a
   diagnostic until it does. Tick T163 only when its done-when holds.

LOWs (to `work/todo.md` at merge, not fixed here):
- `tests/cases/run/panic-kills-children.byn:5` passes on macOS without checking anything (no `/proc`).
- `src/emitter/cprint/channel.byn:45-49` `t86DropCall` falls back to `byn_child_pipe_drop` instead of matching
  `childReader`/`childStdin` by name.
- `docs/specs/027-concurrency/027-tasks.md:586` T164: note that `diag/chunk-escapes-buffer.{byn,diag}` already landed.

Reviewer's view on the open questions (owner decides; recorded in `docs/handoffs/2026-12-07-owner-decisions.md`):
W3B-1 (c) a new label `read(into:)`; W3B-2 keep the emitter check; W3B-3 add the cancel point after a `Child` drop;
W3B-4 needs its own task (a `Child?` local never killed breaks "a child never survives its owner"); W3B-5 fine, CI must
set `BAYAN_EXE`.
