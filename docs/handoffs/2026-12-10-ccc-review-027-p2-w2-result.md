# Result (ccc): independent review of 027-p2-w2
Status: done
Brief: `docs/handoffs/2026-12-10-ccc-review-027-p2-w2.md`. Reviewed: `7729a9ed9a..7a5c015005` (without `bootstrap/bayan.c`).
Compiler: `bash scripts/bootstrap-build.sh` stage 1 (the reviewed code), then the fixed compiler built with it
(`<stage1> build --mode safe --package src -o tmp/bayanR src/driver`). Probes in `tmp/p/` (not committed).

Fixes: source `439f11a09`, cases `eeebbe7ba`.

## Findings

| Severity | file:line | finding | failure scenario | evidence | fixed in |
|---|---|---|---|---|---|
| HIGH | `src/semantics/region2.byn:1689` (`rootLocal`) | `g.value` of a `MutexGuard`/`AsyncMutexGuard` is writable (`checkWritable`), but `rootLocal` stops at the `.guardValue` builtin call, so a write through it has no root: no `Mutation`, no `ref` root | `for x in g.value { g.value.append(x) }` and `both(ref g.value, by: g.value)` pass `check`; the same code on a `ref List<i64>` is BYN3004 / BYN3005. Iterator invalidation and aliasing through every guard | ran: `tmp/p/m`, `tmp/p/o` no error; control `tmp/p/n` BYN3004 + BYN3005 | `439f11a09` (+ `diag/mutex-guard-value-borrowed`) |
| MEDIUM | `src/semantics/sendable.byn` (`t224Vouched`) | `@sendable because` is stored for the declared type, which for a generic is the template; instances (`Holder<i32>`) are other types and are never vouched | `@sendable because "…" struct Holder<T> { Receiver<T> inbox }` passes its own check, then `Channel<Holder<i32>>.open` is BYN6017 | ran: `tmp/p/a2` BYN6017 | `439f11a09` (+ `diag/sendable-because-generic`) |
| MEDIUM | `src/emitter/cprint/expr.byn:823`, `runtime/bayan-rt.h` | `WorkerCount` is a built-in enum with no `byn_builtin_WorkerCount` C type (built-in enums take theirs from the runtime header, as `ChildStream`) | `provide io: Io.Evented(workers: .perCore) { … }` passes `check`; `bayan run` is BYN4001 (C compiler rejects the generated C) | ran: `tmp/p/c` BYN4001 | `439f11a09` (+ `run/io-evented-percore-trap`) |
| MEDIUM | `src/emitter/cprint/expr.byn:823` (`.ioEvented`) | the lowering emits only `arguments[0]`; `compute:` and `blocking:` are bound but never evaluated | `Io.Evented(workers: 1, compute: side())` never calls `side()`: a silent drop of a written call | ran: `tmp/p/d` printed `ok` only | `439f11a09` (+ `run/io-evented-sizes-evaluated`) |
| MEDIUM | `src/semantics/calls.byn:1778` (`t218BindWorkerSize`) | replaces `t20BindArgument` for `Io.Evented` and drops its modifier check | `Io.Evented(compute: ref n)` accepted (phase 1 refused `ref` before `workers:`) | ran: `tmp/p/q` no error | `439f11a09` (+ `diag/io-evented-size-modifier`) |
| LOW | `src/emitter/cprint/common.byn:140` | `Mutex`/`Arc`/`Atomic` programs pass `check`; `build` is a compiler panic ("no C type for Mutex<i32>"), not a diagnostic (T246/T276/T291) | `bayan run` of `let m = Mutex(5)` | ran: `tmp/p/e` | `work/todo.md` |
| LOW | `src/emitter/cprint/expr.byn` (`.ioEvented`) | `Io.Evented()` and `.perCore` trap with "Io.Evented(workers:) must be 1", though no such `workers:` was written | `bayan run` of `Io.Evented()` | ran: `tmp/p/b` | `work/todo.md` |
| LOW | `src/semantics/region2.byn:2028` (`mayBorrow`) | a guard handle is not "may borrow", so `both(ref g.value, by: g)` is not BYN3005 | callee reads the list through `g` while appending through the `ref` | ran: `tmp/p/m` (after the fix, only the loop is reported) | `work/todo.md` (T242) |
| LOW | `src/semantics/compile.byn:1476` | `@sendable` twice on one type is accepted | — | ran: `tmp/p/k` | `work/todo.md` |
| LOW | `src/semantics/compile.byn` (`t11CheckAttributeList`) | `@sendable` on an interface member is not checked (P2W2-6); P11 says BYN1016 elsewhere, so the conservative option is to refuse it. Every attribute on an interface member goes unchecked today (`@whatever` too) | — | ran: `tmp/p/k` | `work/todo.md` |
| LOW | `src/semantics/builtins-027.test.byn:272` | one `contains` line stands for three refused calls; `g.unlock(1)`, `r.share(2)`, `Mutex()` asserted nothing | a regression in one of them goes unnoticed | read | `work/todo.md` |
| LOW | `docs/specs/027-concurrency/027-tasks.md` T270 | ticked, but its done-when's capture-free function shape 0 is not done (P2W2-3) | — | read | `work/todo.md` |
| LOW | `src/semantics/sendable.byn:23` | a recursive type reads "`Node` … `Node` is `Node`", naming no part | — | read (test block "a recursive type …") | `work/todo.md` |
| LOW | `tests/cases/run/io-evented-workers-dynamic-trap.byn:2` | comment still names BYN6013 for a constant | — | read | `work/todo.md` |
| LOW | `src/semantics/calls4.byn:1008` | a guard's `.value` is writable through a read-only guard parameter; spec gap | `void f(MutexGuard<i64> g) { g.value = 3 }` accepted | read | `work/todo.md` (owner) |

Counts: HIGH 1 found / 1 fixed; MEDIUM 4 / 4; LOW 10, all in `work/todo.md`.

Tasks against their done-when: T218, T219, T294, T277, T220, T269, T241, T249, T250, T287, T288, T279, T224, T278, T225,
T280, T226, T231, T227, T283, T228, T229, T230 hold (T230's listing includes `type distinct`, which is a struct
internally; checked with `tmp/p/r`). T270 does not fully (above). T241's "for the guard's lifetime" is T242's work
(guard escape), not ticked here.

Questions P2W2-1..7 against the spec: 1, 2, 3, 5 and 7 took the conservative option. 4 is wording. 6 did not: P11
says `@sendable` anywhere but a nominal type is BYN1016 (LOW above). P2W2-3 contradicts T270's done-when; the owner
should either accept the deferral on the task line or ask for a capture-free function type.

## Test runs (fixed compiler `tmp/bayanR`, Linux x64)

- `diag/` 1127 passed, 1 pending (`sendable-because-c-handle`, spec 023 #17).
- `run/` 549 passed, 3 pending.
- `manifest/` 23 passed.
- `src/semantics` test blocks 488 passed; `src/driver --only 'audit t2'` 3 passed; `src/emitter` test blocks 603 passed
  (the first run had 602 and one failure, "cli t29: types, check and the failure footer", which passed alone and on
  the rerun: the shared `tmp/t29s1-cli` directory the wave 2 handoff also saw).
- `cli/` 4388 passed, 62 failed, 44 pending, and the same 62 fail with the unfixed stage 1 (diffed lists): this
  container runs as root (unreadable/unwritable paths are readable) and has no cross toolchains.
- `cc -std=c11 -fsyntax-only -Wall runtime/bayan-rt.c` OK; `scripts/selfhost/gen-driver-files.sh --check` OK.
- Not run: the full `scripts/test.sh`, Windows, macOS, mutation runs.

## Break-checks (each fix reverted, compiler rebuilt, its case run, file restored)

- F1 `region2.byn` reverted: `diag/mutex-guard-value-borrowed` failed.
- F2 `sendable.byn` reverted: `diag/sendable-because-generic` failed.
- F3 `runtime/bayan-rt.h` + `src/driver/runtime.byn` reverted: `run/io-evented-percore-trap` failed (C compiler error).
- F4 `expr.byn` reverted: `run/io-evented-sizes-evaluated` failed.
- F5 `calls.byn` reverted: `diag/io-evented-size-modifier` failed.

## Open points for the owner

- F3 adds one typedef to `runtime/bayan-rt.h` (and regenerates `src/driver/runtime.byn`), files wave 1 owns; the
  merge with `feat/027-p2-w1-workers-ccc` may conflict there and is a one-line resolution.
- F4 changes the phase 1 helper `bynh_io_evented` to take `compute` and `blocking` (unused); T266 replaces it.
  `run/io-evented-percore-trap` records the phase 1 trap and must be re-recorded when T266 lowers `.perCore`.
- F2: a generic `@sendable because` is still checked on its template (borrow, `Owned`, or a bare `T` field is
  BYN6017 at the attribute); its instances are walked under the vouch, so their own `Owned`/borrow parts are still
  refused at `Channel<T>.open`.
- Whether a read-only guard may write its `.value` (last LOW) is a spec question for `docs/bayan-questions.md`.
- `bootstrap/bayan.c` not regenerated.
