# w3b fix criteria, round 2 (review of 5a027b3589..ab89b80786)

Status: open
Release: unscheduled
Sources: review worker w3b-fix-review 2026-12-07 against docs/handoffs/2026-12-07-w3b-fix-criteria.md

Round 1 result: MEDIUM 1 (cc.runsFibers) met; MEDIUM 3 (T163/T164) met. MEDIUM 2 is partly met: the cases exist but
neither can fail when the code they guard is broken. Landing bar is 0 HIGH / 0 MEDIUM; fix both MEDIUMs below, LOWs
are optional (they go to work/todo.md otherwise).

## MEDIUM A: `tests/cases/run/child-drop-cancel-parked.byn` cannot detect an unshielded drop
The child is SIGKILLed before the park in both versions, so "gone" prints whether or not `byn_sched_child_wait_until`
is shielded from the cancel: an unshielded wait returns false, `byn_sched_child_forget` orphans the child
(`runtime/bayan-rt.c` ~5815), the sweep reaps it before `main` probes, same output.
Done when: the case observes something only the shielded path produces (e.g. a line printed after the drop returns,
or ordering against `failer`), and the commit message records the break-test: make the wait cancellable, the case
fails, `git checkout --`.

## MEDIUM B: `tests/cases/run/child-drop-evented.byn` never reaches the orphan path
It only reaches the `exited == true` branch of `byn_child_drop` (`bayan-rt.c` ~6898): `exec sleep 30` dies within the
kill-wait, so `byn_sched_child_forget` never runs, and the criterion's own break-test (skip `forget`) changes nothing.
Done when: a case drives a child that outlives `byn_child_kill_wait_ms` (or the kill-wait is shortened for the test by
an existing knob, not a new one invented for it) so `forget` → orphan → sweep reap runs, and skipping `forget` makes
the case fail (break-test recorded in the commit message).

## LOWs (optional)
- `diag/chunk-crosses-channel.byn`: never reads or sends a chunk; passes on `isBorrow` alone. Send a chunk, or say in a
  comment that BYN3217 fires at channel open by design.
- `diag/chunk-alias-next-read.byn`: no case for a read into a temporary buffer (`r.read(to: Untrusted(stackalloc u8[64]))`)
  through the new non-local `lendBorrow` (`region2.byn` ~332).
- `027-tasks.md` T163/T164 unticked; tick once their done-when is shown.

Rules unchanged: source, tests and expected files in separate commits; expected files from `BAYAN_UPDATE=1`.
