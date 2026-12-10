# Result: independent review of `land/callbacks-base`
Status: done
Release: unscheduled
Sources: `docs/handoffs/2026-12-10-1725-ccc-review-callbacks-landing.md`; `land/callbacks-base` at `874093a0c`

Branch `review/callbacks-landing` (off `dev` `2c43b5909`). Merge `94063e8bc` brings in `land/callbacks-base`. Compiler
built from `bootstrap/` as `scripts/pinned-bayan.sh` does, then `build --mode safe --package src src/driver` from the
branch source. Probes went in `tmp/rv/p/` and were built with `--emit-c`, then cc with `-fsanitize=address,undefined`.
Most attention went to `ed539d934` (`Owned<dyn I>`), `5f08f43dd` and `90353e429`. The code findings are all in
`ed539d934`.

## Findings

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| HIGH | src/emitter/cprint/own.byn:41 | The debug ownership checker treats an `Owned<dyn I>` as a pointer and passes its fat pointer to `byn_own_claim`/`byn_own_drop` as storage | Any `--mode debug` build (or `// mode: debug` case) that holds an `Owned<dyn I>` fails in the C compiler, BYN4001 (`run/owned-dyn-handlers` included) | ran | `5693fbf90`, expected `946ab4e53` |
| HIGH | runtime/bayan-rt.c:1511 | `byn_owned_release` frees the box but leaves its entry in the debug owner table | Debug build: after a reassignment or a released local, the next box malloc puts at that address panics "second owner of Owned<dyn ITick>" (`run/owned-dyn-debug` panicked at line 30 before the fix; ASan's quarantine hides it) | ran | `5693fbf90`, expected `946ab4e53` |
| HIGH | src/semantics/builtins.byn:1580 | `.value` of an `Owned<dyn I>` returns the box itself as a `dyn I` that nothing owns or borrows | Safe mode: `let v = h.value; h = Owned(Counter {…}); v.click(1)` is a heap-use-after-free (ASan) | ran | `c6922f16a`, expected `0b8900ed3` |
| MEDIUM | src/semantics/conversions.byn:59 | That `dyn I` converts to `dyn ref readonly I` by identity, but the two C layouts differ | `show(h.value)` passes the checker, then the C compiler fails (BYN4001) | ran | `5693fbf90` guarded the conversion. `c6922f16a` took `.value` away, which made the guard unreachable, so the guard was removed again. `diag/owned-dyn-value-borrow` covers both forms |
| MEDIUM | tests/cases/sem/, tests/cases/cli/ (frozen) | The branch changes 18 frozen cases' output on purpose (BYN2822 lifted, the BYN2822 and BYN1016 pages, `byn_owned_new` in emitted C), but the landing prep ran neither `sem/` nor `cli/` and added no DIVERGENCES rows | The landing gate's golden part fails: 9 `sem/` and 9 `cli/` cases (each passes on `dev`) | ran (`sem/` and `cli/` on the branch, then the failures on `dev`'s compiler) | `41e028df7` and `9ad270d25` (DIVERGENCES rows), expected `9a7e96f7b`, `fb91a2d44` |
| LOW | src/semantics/conversions.byn:47 | `Owned<S>` does not convert on to `Owned<dyn I>?` | `o = Owned(Counter {…})` into an optional handler is BYN2202 | ran | work/todo.md |
| LOW | src/emitter/lowerchannel.byn:47 | A by-value `Owned<dyn I>` parameter without `move` never releases its box | `take(Owned(…))` in a loop leaks 24 B per call (LSan: 4.8 MB over 200,000 calls). A `move` parameter releases the box, as the spec 027 handles do | ran | work/todo.md |

What held up under probes (ASan and LSan, safe mode): a box moved into a list row, returned with `return move`,
passed to a `move` parameter, moved conditionally inside a loop, reassigned, or released on `return` or `break` gives
no double free, no use after free and no leak. Two more checks passed: `==` and formatting of `Owned<dyn I>` are
rejected (BYN2208, BYN2225), and a conformer's fields stay unreleased, as a plain struct's do in 0.5 (Q1329 (6)). The
LOW fixes of `bf82448f6` were checked: every `Region` copy carries `isLambda`, and the `trySend` panic and the BYN1016
and BYN2821 changes are covered by their cases. Expected lines in `5f08f43dd`, `b2b9ff0a2` and this branch were
recorded with `BAYAN_UPDATE=1`.

Counts: 3 HIGH, 2 MEDIUM, all fixed. 2 LOW, both added to `work/todo.md`.

## Tests (compiler built from `5949b1390` source)

- `bayan test tests/cases --only`: `diag/` 1278 passed; `typed/` 18 passed; `run/` 601 passed, 3 pending (other OS);
  `emit/` 1 passed; `parse/` 937 passed (run with the compiler before `c6922f16a`, which touches only semantics).
- `sem/`: 6340 passed and 10 failed before the re-recording. Nine of those were the MEDIUM above and now pass. The
  tenth, `sem/SelfhostPathT4Tests/DiagnosticsAreTheCSharps-23`, fails on `dev` (`2c43b5909`) too, so it is not this
  branch's.
- `cli/`: 4383 passed, 71 failed, 44 pending before the re-recording. Nine of the failures were the MEDIUM above and now
  pass. The other 62 fail the same way on `dev`'s compiler in this container, so they come from the environment.
- Test blocks (`bayan test --package src`): `src/semantics` 464, `src/parser` 70, `src/emitter` 580,
  `src/emitter/cprint` 521 passed; `src/driver --only 'bound: owned-dyn'` 1 passed.
- `bash runtime/tests/run.sh`: 41 ok, 0 failed, 16 skipped (`owned-box.c` ok).
- `gen-driver-files.sh --check` ok; `freeze-check.sh` ok (57188 files); `golden-commit-check.sh origin/dev..HEAD`
  clean (54 commits).

## Break-checks

Each fix was reverted in a copy of `src/`, the compiler rebuilt, and the case run:
- `own.byn` reverted: `run/owned-dyn-debug` fails (BYN4001, the C compiler rejects `byn_own_drop`).
- `runtime.byn` (the runtime change) reverted: `run/owned-dyn-debug` fails (the "second owner" panic).
- `conversions.byn` reverted (before `c6922f16a`): `diag/owned-dyn-value-borrow` fails.
- `builtins.byn` reverted: `diag/owned-dyn-value-borrow` fails (expected BYN2003).

## Conflicts resolved in the merge

- `CHANGELOG.md`, `docs/bayan-progress-log.md`: kept both sides' entries.
- `docs/bayan-questions.md`: `dev` had taken Q1328 for `bayan mcp` (plan 021 T4) after the landing branch checked it.
  The callbacks question is now Q1329 (table row, heading, and its reference in the callbacks progress entry).
- `tests/cases/FREEZE.tsv`: took `dev`'s side, then rewrote it with `freeze-check.sh --write`.
- `tests/cases/emit/run-c.sha256` merged cleanly. `emit/` passes.
- None in code.

## Open points for the owner

- Q1329 may collide again: `feat/test-cases-const-list` claims Q1328–1329 and BYN2851–2852, and `feat/path-deps`
  claims BYN2851–2869. Whichever lands second renumbers.
- `bootstrap/bayan.c` and `bootstrap/bayan-rt.c` are not regenerated (`runtime/bayan-rt.c` changed). The landing does
  that.
- An `Owned<dyn I>` in a field, list element or optional, or in a plain parameter, is never released (Q1329 (6), LOW
  above). Derived cleanup is the owner's (6b).
