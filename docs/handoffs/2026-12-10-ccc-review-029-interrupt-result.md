# Result (ccc): independent review of 029-interrupt (`4df7f1581c..7ab3273322`)
Status: done (review); the work lands through `merge/029-up`
Release: unscheduled
Sources: `docs/handoffs/2026-12-10-ccc-review-029-interrupt.md` (brief), `docs/handoffs/2026-12-09-ccc-029-interrupt.md`

Brief: `docs/handoffs/2026-12-10-ccc-review-029-interrupt.md`. Branch: `claude/autocompact-250000-v1ecmd` (the session's
assigned branch, in place of `docs/ccc-review-029-interrupt`). VM: Linux 6.18, 4 CPUs, gcc 13.3, no zig.

Read: `AGENTS.md`, the 029 handoff (Status, Questions), 029-spec R6, 029-plan (*Interrupt forwarding*), 029-tasks T5, T6, T9,
decisions 2026-12-03-016 and -017, and the whole diff except `bootstrap/bayan.c`. `docs/lessons/for-ai.md`, which the brief names,
does not exist in this checkout (no `docs/lessons/` directory).

Severity counts: HIGH 0, MEDIUM 1 (fixed), LOW 8 (to `work/todo.md`).

## Findings

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| MEDIUM | `runtime/tests/interrupt.c` (grace checks); rule at `runtime/bayan-rt.c` `byn_forward_handler` | The grace-by-depth rule (017 item 1: `max(150, 1500 − 250 × depth)`, none at depth 6) was tested at depth 0 only. | A change to the step (250 → 100 or 300) or to depth 6 (no grace → 150 ms) passed `runtime/tests`; the order between levels that R6 depends on could break unnoticed. | ran: those three mutations of `bayan-rt.c`, 16 checks, all `ok` before the fix | 003f9f3ac9 (checks at depths 3, 5, 6, and the child sees min(depth + 1, 6)) |
| LOW | `tools/selfhost/result-cache.byn:1120`, `scripts/test.sh:183` | The key hashes min(tool depth + 1, 6), but `test.sh` passes the inherited value to the parts unchanged, and the tool runs one Bayān level below it (`bayan run`). | Inherited depths 4, 5 and 6 share a key while the parts get different graces, so the cache could reuse a pass recorded at a different depth. Unset, `0` and `abc` also share a key, but they mean the same depth. | read (the key could not be run here: it needs zig on `PATH`) | todo; open point 1 |
| LOW | `src/driver/test.byn:448` | An interrupted `bayan test` leaves its pool directory `<temp>/bayan-test-*`. | Every Ctrl-C leaves a directory, and nothing removes it. The `interrupt:` blocks leave 3 per run. The todo line "rv-029-wp1 item 5" assigned this to T9, which does not cover it. | ran: 3 dirs in `/tmp` after the 7 blocks | todo |
| LOW | `src/driver/test.byn:1271` | A watched run reports "the progress watcher stopped early" whenever `sh` ends abnormally before `finished` exists. | `sh` killed from outside: the run fails with a misleading cause. | read | todo |
| LOW | `src/driver/test-interrupt.test.byn:13` | `intrLib` is unused; its text is pasted into four blocks. | Edits to the helper miss the copies. | read | todo |
| LOW | `src/driver/test-interrupt.test.byn:208` | The watcher block kills the watcher after a fixed `sleep 1`. | On a loaded host the watcher has not started yet, the run passes and the block fails. | read | todo |
| LOW | `src/driver/test.byn:1228` | A doc comment still says `Io.run` holds the script's stderr. | Stale doc. | read | todo |
| LOW | `runtime/bayan-rt.c:4853`, `:4660` | Forwarding assumes one thread. `sigprocmask` is per thread, and `PR_SET_PDEATHSIG` fires when the forking thread exits. | Once spec 027's runtime worker threads start children, a signal can reach another thread inside the blocked window, and a worker thread's exit SIGKILLs its timed child. | read (no threads in this runtime today) | todo; open point 3 |
| LOW | `runtime/bayan-rt.c:5058` | Windows `Io.runBatch` passes the inherited environment (I029-7). | A batch child sees the caller's depth, not min(depth + 1, 6) (017 item 2). | read | todo |

Checked and not counted (each tried against the code or run):
- Handler signal safety: it calls only `kill`, `waitpid`, `clock_gettime`, `nanosleep`, `sigpending`, `sigaction`, `sigprocmask`, `raise` and `_exit`. The depth is read before the handler is installed.
- Every return path removes its entry: reap, failed wait, unreaped timeout, and `runGroup` with `waitid(WNOWAIT)` then a blocked reap. A failed start adds no entry and restores the mask.
- `byn_rt_run_group` releases the captured streams on the signalled and timeout results too, so nothing leaks.
- The fork child resets the handler and restores the mask before exec, and glibc's `posix_spawn` resets handled signals.
- No `setenv` exists in the runtime, so a lazy read gives the startup value (I029-1 holds).
- `goldenBuildArgs --package` affects only `run/rt-internal-run-group`: it is the one run case with a `package.byn`; the 19 others are diag cases, built by `goldenDiag`.
- Every `rtInternal*` switch has the new member.

Questions I029-1 to I029-8, checked against the spec and decisions:
- Conservative or within what the plan names: I029-1, -2, -3, -5, -6, -8.
- I029-4: see the LOW above. It does not meet decision 017 *Consequences*, and fixing it needs a name that 017 does not give.
- I029-7: follows the handoff's "no other Windows runtime change". It leaves 017 item 2 open for batch files.

## Tests run

| command | result |
|---|---|
| `bash runtime/tests/run.sh` (before the fix) | 20 ok, 0 failed, 15 skipped |
| `bash runtime/tests/run.sh` (after 003f9f3ac9) | 20 ok, 0 failed, 15 skipped; `interrupt.c` 16 checks (grace: depth 0 1521 ms, depth 3 771 ms, depth 5 265 ms, depth 6 11 ms) |
| `bayan test --package src src/driver --only 'interrupt:'` (driver built from `bootstrap/` at HEAD) | 7 passed, 18.9 s |
| `bayan test tests/cases --only 'run/rt-internal-'` | 1 passed |
| `scripts/selfhost/gen-driver-files.sh --check`; `runtime/` = `bootstrap/` rt files | clean; identical |

Break-checks:

| mutation | how it was run | result |
|---|---|---|
| step 250 → 100 | `interrupt.c` built directly against the mutated runtime | depth 3 failed (1216 ms, over 1050); depth 5 failed (1011 ms, over 550) |
| step 250 → 100 | `run.sh` with `runtime/bayan-rt.c` patched | `FAIL interrupt.c`, 19 ok / 1 failed; restored with `git checkout --` |
| step 250 → 300 | `interrupt.c` built directly | depth 3 failed (617 ms, under 750); depth 5 failed (163 ms, under 250) |
| depth 6 grace 0 → 150 | `interrupt.c` built directly | depth 6 failed (162 ms, over 120) |

The real runtime passes all 16 checks.

## Open points for the owner
1. I029-4 and decision 017 *Consequences*: how should `scripts/test.sh` give the tool the value it delivers? For example, as an argument to `key`/`lookup`/`record`, after exporting the normalized decimal. 017 names neither. Until then, depths 4 to 6 share a key.
2. Still owed from the original handoff: macOS (`runtime/tests/run.sh`, the `run/io-run-*` spawn path, `--only 'interrupt:'`) and wp1 (`interrupt-windows.c`). Not run here.
3. Spec 027 phase 2: the forwarding code needs a thread review before the runtime worker threads merge (the LOW above).
4. The pool directory left after an interrupt (the todo line from rv-029-wp1 that names T9): fix it in T9 or reassign it.
