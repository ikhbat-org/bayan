Status: done (review branch pushed, not merged)
Release: unscheduled (lands with `feat/027-p2-w6-locks` when ready)
Sources: docs/handoffs/2026-12-12-ccc-review-027-p2-w6.md, docs/handoffs/2026-12-11-1700-ccc-027-p2-w6-locks.md (Status, Questions), docs/specs/027-concurrency/027-tasks.md (T242–T292), docs/specs/027-concurrency/027-plan.md (P12–P16)

# Result: independent review of 027-p2-w6 (locks, `Arc<T>`, `Atomic<T>`)

Branch `review/1212-027-p2-w6` (off `dev`), with `origin/feat/027-p2-w6-locks` (`9af331a048`) merged in `f2e83665a`.
Reviewed: `git diff c52315403b..9af331a048 -- . ':!bootstrap/bayan.c'` (72 files), with two lenses (correctness, then
consequence), each ticked task against its done-when line, and P2W6-1…8 against the plan. `docs/lessons/for-ai.md`,
which the brief names, does not exist in this checkout.

## Merge

Two conflicts, both resolved in the merge commit:
- `docs/bayan-progress-log.md`: both entries kept (`dev`'s rt-object-cache entry, then the branch's wave-6 entry).
- `bootstrap/bayan.c`: `dev`'s side taken. The seed is regenerated at landing; `scripts/bootstrap-build.sh` builds
  stage 0 from it and stage 1 from the merged `src/` (checked: both stages build).

## Findings

Counts: HIGH 1 (fixed), MEDIUM 4 (fixed), LOW 3 (to `work/todo.md`). Evidence "ran" means a probe or test was run;
"read" means it is evident from the code.

| Severity | file:line (at `9af331a048`) | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| HIGH | `src/emitter/cprint/lock.byn:21` (P2W6-4), `src/semantics/region2.byn` (no check) | A store into a lock's `T` made through a `ref`/`out` parameter, a `ref this` receiver of a user method, or a `mutableSpan()` is not relocated into `byn_general` (P13). | A child fiber calls `fill(ref g.value, as: word)` or writes `g.value.mutableSpan()[i] = word`; its arena is freed when it ends; `main` reads the list. | ran: ASan heap-use-after-free on both probes. | `118ee3e2e`: BYN6025 `SharedPlaceLent` refuses such a lend when the place's type holds heap data (conservative; Q1381 (2)). |
| MEDIUM | `src/semantics/heldacross.byn:311` (`t243Loop`) | The loop body is walked once, and guards alive at `continue`/`break` are dropped from the join. | `var g = m.lock(); g.unlock(); for i in 0..2 { Fiber.sleep(…); if i == 0 { g = m.lock() } }` compiles; iteration 2 sleeps holding an OS lock (L064). Same through a `continue`, and after a `break`. | ran: no diagnostic before, three BYN6020 after. | `118ee3e2e`: second walk from the union, `continued`/`broken` sets. |
| MEDIUM | `src/semantics/generics.byn:240` (P2W6-2) | The held-across pass skips generic functions (templates and instances). Not the conservative option. | `void hold<T>(Mutex<T> m) { let g = m.lock(); Fiber.sleep(for: 1ms) }` compiles and runs. | ran. | `118ee3e2e`: the pass (and BYN6025's) runs on the template (Q1381 (1)). |
| MEDIUM | `src/emitter/cprint/types.byn:322` (`t7FunctionSignature`) with `src/semantics/symbols.byn:971` (`paramByPointer`) | A borrowed parameter holding an `Atomic` became a pointer in the function, but a function type's C signature and its thunk kept it by value. | `apply(s, by: inc)` where `void inc(Stats s)` and `Stats` holds an `Atomic`: BYN4001, the C compiler rejects the thunk and the indirect call. A regression of 345c83e88. | ran: BYN4001 before; `2 15` after. | `118ee3e2e`: the function type passes such a parameter by address (`semantics.typeByPointer`). |
| MEDIUM | `src/semantics/symbols.byn:971` (P2W6-6) | A loop variable or pattern binding that borrows its subject is a C copy, so `Atomic` members on a cell in it act on the copy. | `for s in stats { s.hits.add(1) }` and `case .counter(let a): a.add(1)` leave the cell at 0. | ran: prints 0. | `03621df90`: BYN2780 on `store`/`add`/`exchange`/`compareExchange` there (conservative; Q1381 (3)). |
| LOW | `runtime/bayan-rt.c:13336` | MSVC `Interlocked*` branch never compiled (P2W6-7). | A cl build of the runtime may fail or misbehave. | read. | `work/todo.md` |
| LOW | `src/emitter/cprint/lock.byn:8` | Locks and `Arc`s in fields, collections or optionals are never dropped (P2W6-3). | A block leaks per such value. | read. | `work/todo.md` |
| LOW | `src/emitter/cprint/lock.byn:69` | An `Arc`'s last drop drops `T` only for a top-level handle `T`. | `Arc<Pool>` with a `Mutex` field leaks the inner block. | read. | `work/todo.md` |

Tried and not counted (shown wrong by a probe): an `AsyncMutex` holder canceled in its sleep releases the mutex (its
drop runs on the cancel path); a `Mutex` guard released on `return`, `break`, `continue`, a `move` into a callee and
`unlock()`; copies of `Mutex`, `Atomic`, `Arc`, guards and structs holding an `Atomic` are BYN2780; spawn and
`dyn ref` calls with an `Atomic` parameter reach the caller's cell; `make().add(1)` on an rvalue compiles; an
iterator's `moveNext` cannot suspend (BYN6005), so `for` needs no suspend check. Runtime read: the `AsyncMutex`
hand-off/cancel race (`wake_at` under the mutex lock, seq-checked; `byn_sched_unpark` takes the mutex lock on the
fiber's home with no other lock held), the `Arc` count (`byn_atomic_add` returns the new value, so `!= 0` is right),
the relock check per thread token. All probes ran under ASan+UBSan unless noted.

Tasks against their done-when lines: T242, T285, T244, T245, T273, T210, T274, T246, T286, T275, T292, T291 hold. T243
("P15 for guards") did not until the loop and generic fixes. T276 names `Interlocked*` on Windows, never compiled (LOW
above). T247 and T282 are correctly left unticked (T238).

Questions P2W6-1…8: -1, -3, -5, -7, -8 are the conservative choice or need nothing (-3 and -7 also LOW above). -2, -4
and -6 were not conservative; each now is (Q1381, `docs/bayan-questions.md`).

## Commits

- `f2e83665a` merge of `feat/027-p2-w6-locks`
- `118ee3e2e` fix (semantics, emitter): loop and generic held-across, BYN6025, `Atomic` parameters in function types
- `8c2a7d3db` docs: BYN6025 page, `diagdocs.byn` and `docs/DIAGNOSTICS.md` regenerated
- `7e1756aa8` test inputs: `diag/mutex-guard-across-loop`, `diag/mutex-guard-in-generic`, `diag/mutex-content-lent`,
  `run/atomic-function-value`
- `6e70d4d73` expected output for those, and the renderer lines in `src/semantics/diag.test.byn` (cause `118ee3e2e`)
- `03621df90` fix (semantics): BYN2780 on a changing `Atomic` member through a loop or pattern variable's copy
- `0fba0c2de`, `dd80124e4` `diag/atomic-through-copy` input and expected output (cause `03621df90`); `b42a6f20b` help wording, `5124be26c` re-recorded
- then: Q1381, `work/todo.md`, CHANGELOG, progress log, this file

Expected outputs were recorded by the fixed compiler (`BAYAN_UPDATE=1`), never typed. `bootstrap/bayan.c` is not
regenerated.

## Tests

Compiler: stage 1 from `scripts/bootstrap-build.sh` on the merge, then `src/` built by it (`--mode safe --package src`);
`BAYAN_EXE` was that compiler.

Final compiler (all fixes, `tmp/bayan-fix3`):
- `bayan test tests/cases --only 'diag/'`: 1410 passed, 1 pending (the 1 pending as before), 0 failed (was 1406 + 4 new).
- `bayan test tests/cases --only 'run/'`: 697 passed, 3 pending, 0 failed (was 696 + 1 new).
- `bayan test --package src src/semantics`: 499 passed, 0 failed (`diag t2` renderer lines for BYN6025 included).
- `bayan test --package src src/emitter`: 618 passed, 0 failed.
- `bash runtime/tests/run.sh`: 70 ok, 0 failed, 17 skipped (platform skips; `lock-threads`, `fiber-stays-on-worker` ok).
- `bash scripts/docs/check.sh`: exit 0 (137 prose warnings, not failing, as on `dev`).
- `scripts/bootstrap-build.sh` on the merge: stage 0 and stage 1 built.
One failure on the way, fixed: `help-language: source/golden helps start with a verb` rejected the first BYN2780 help
wording ("act on …"); reworded ("call it on …"): `b42a6f20b`, expected output `5124be26c`.

## Break-checks

Each fix reverted by a length-changing edit, a compiler built from the mutant, `git checkout -- src` to restore:

- Loop walk (second walk off, `again.length > before.length + 1000`), template check off (`&& fn < 0`), BYN6025 off
  (`return if fn >= 0`), function-type star off (`!borrowed ? "*" : ""`), one mutant compiler: all four new cases
  failed: `diag/mutex-guard-across-loop` (first report `Fiber.yieldNow` instead of `Fiber.sleep`: the loop's next
  iteration missed, the `break` part still caught), `diag/mutex-guard-in-generic` (no output),
  `diag/mutex-content-lent` (no output), `run/atomic-function-value` (BYN4001, the thunk rejected by cc). Restored.
- BYN2780 for an `Atomic` through a copy off (`|| root >= 0`): `diag/atomic-through-copy` failed (no output). Restored.
- Each probe of the HIGH ran under ASan before the fix (heap-use-after-free) and is a BYN6025 after it.

## Open points for the owner

- Q1381 (1)–(3): the three conservative refusals stand until decided; BYN6025 is a new code (next free in 6xxx; a
  wave-5 branch claiming 6025 would renumber).
- A BYN6020 is now reported in a generic function that is never instantiated, as ownership errors are.
- `CHANGELOG.md:12` on `dev` holds a stray diff3 marker (`||||||| 3fb514c446`) from an earlier merge; not touched here.
- `work/todo.md`'s 2026-12-11 LOW on `src/emitter/cprint/common.byn:167` (`Atomic(i64(0))` panics the compiler) is
  closed by T276's lowering on this branch.
- Not run: Windows, TSan (T260), `sem/`, the full `scripts/test.sh` (wp1's job).
