# 015 — Test run id: delivered, not hashed; process-group record over an inherited pipe

Status: done; record, 2026-12-03.
Release: unscheduled
Sources: spec 029 Q1–Q4 (`docs/specs/029-parallel-tests-assert-diff/029-spec.md` *Open questions*); spec 020 R4, R27.

Owner decision on spec 029 Q1 (option A, tightened), with Q2–Q4 answered conservatively by the dispatcher meanwhile.

## Problem
Spec 029 needs two per-run values in every test child: the run id (`Test.tempDir()`, R7) and where the
process-group record lives (SIGINT cleanup, R6). Spec 020 R4 gives a cacheable unit only allow-listed environment
variables and hashes every allow-listed value into the key, so a per-run value would make every key unique.

## Decision
1. **One exception, a closed list.** Spec 020 R4 names exactly one variable that is delivered to a unit but not
   hashed: `BAYAN_TEST_RUN_ID`. No prefix rule; adding a name is a spec change.
2. **The runner owns it.** `bayan test` sets the value itself and overwrites any value the caller set.
3. **Test code cannot read it.** `Env.get("BAYAN_TEST_RUN_ID")` returns absent; only `Test.tempDir()` reads it,
   through a runtime-internal path. It still passes to child processes with the inherited environment.
4. **The process-group record does not use the environment.** The record mechanism is not built yet, so it takes
   option C: the driver holds the read end of a pipe and every descendant inherits the write end at a fixed file
   descriptor number; the runtime writes each process group it creates there when that descriptor is open and
   marked as the record. `BAYAN_TEST_PGRP_RECORD` is not introduced. Windows: `/plan` picks the mechanism (a job
   object is the expected one); it may not add an environment variable.
5. **Nightly double run.** Spec 020's nightly verification (R27) runs each cacheable unit twice, with different run
   ids and a different working directory, and compares the two results; any difference is a finding, handled like
   any other verification finding (the unit is barred).
6. **Temp paths in output.** A golden that would print a `Test.tempDir()` path normalizes it to `{tmp}`. No golden
   prints one today and the golden runner has no such normalization yet; it is added by the first change that needs
   it.

## Rejected
- Option B, a fixed path under the run's directory: the child still needs to learn the run's directory, which is
  the same problem.
- A prefix rule (`BAYAN_TEST_*` not hashed): leaks future variables out of the key without a spec change.
- Both values as non-hashed variables: two exceptions where one suffices.

## Consequences
- 020 R4 and its guard law change wording (one named exception); 020 R27 gains the double run.
- 029 R6 and R7 change; Q1 is resolved. Q2–Q4 carry the dispatcher's conservative answers until the owner says
  otherwise.
- `Env.get` hiding one name is a runtime change in 029's build, with a `run/` case.
- Item 4 is superseded by decision 2026-12-03-016 (each spawner forwards interrupts to the groups it created; no
  record).
