# 0027 — Concurrency: `scope`, `spawn`, cancellation, streamed child processes

Status: draft (owner decisions 2026-11-23 accepted: D1–D8; owner answers 2026-11-27 and 2026-12-02; plan Needs decisions 1 and 2 are open, and the plan's interim options hold; text written 2026-12-03)
Release: unscheduled (phase 1 planned for 0.5.0)
Sources: spec 027 (`docs/specs/027-concurrency/027-spec.md` R1–R14, R20, D1–D8) and its plan (Decisions 1–10, Data / interfaces); `docs/bayan-concurrency.md` (design R1–R7, confirmed 2026-11-01; §12, the round-4 rewrite table); SPEC §13 as left by revision 0023; revisions 0025 and 0026

## Problem

1. §13 has been a placeholder since revision 0023: it says 0.x programs are single-threaded and points to `docs/bayan-concurrency.md`, a design, not normative text. Spec 027 builds phase 1 of that design for 0.5.0, so the spec needs the rules it builds.
2. The rest of the spec still describes the removed design: §1's `Async` row and Appendix A cite `async`/`await` as reserved for a future form, §7.6 says `defer failing` runs on cancellation without saying which form, §7.7 spells `Io.evented()`, §14 says fiber parking is not built and gives `provide` no `io` handler, §16.5 has a free `sleep(for:)`, §20 names `Io.Simulated` without a scheduler, and §21.4 and §23 have scripts write `#:io threaded`, an `Io` that design R1 removed.
3. §8 numbers the built-in error variants; the new sets `DeadlineError` and `ChannelError` and two new `IoError` variants change those numbers and the user-variant start.
4. Design §12 says the `Io.Blocking` deadlock panic names "both" fibers; when one fiber waits on a channel no running fiber sends to, there is no second fiber to name (spec 027 D7).

## Decision

1. **Where fibers run (R12, R13, D1).** Phase 1 runs one worker thread with many fibers. `Io` has three implementations: `Io.Evented(workers: 1)`, `Io.Blocking` and `Io.Simulated`; `Io.Threaded` does not exist. Every entry point (`bayan run`, a built program's `main`, scripts) uses `Io.Evented(workers: 1)`; a constant `workers:` other than 1 is BYN6013 and another value traps. In a script, `#:io evented` and `#:io blocking` choose the `Io`; `#:io threaded` is an input form for `#:io evented` (BYN1082); any other word is BYN1083; a `#:io` line outside the entry file, or a second one in it, is BYN1084. Libraries never choose an `Io`. The compiler's own source uses none of this, so the bootstrap stays single-threaded.
2. **`scope` and `spawn` (R1, R2, R3, R4, D6).** `scope`, `shield` and `spawn` are contextual keywords: `scope` and `shield` at the start of a statement before `{` or `( … ) {`, `spawn` before a name on the same line. `spawn` outside a `scope` block is BYN6009. A `scope` is a block, not a closure: `return`, `break`, `continue` and `try` keep their meaning; leaving the block early cancels unfinished children and waits for all of them; definite assignment flows out, except from a scope with `cancel:`. `spawn f(…)` returns a `unique` `Task<T>` that borrows its scope (§9.4 rule 8); `join(move this)` returns the child's value or propagates its failure. A bare `spawn` statement is exempt from BYN3201. By default the first child failure, joined or not, cancels the siblings and fails the scope, whose error set is the union of the body's and the children's; under `policy: .collectAll` no sibling is canceled, each `join()` returns its own result, the scope's set is the body's alone, and a bare `spawn` of a function that can fail is BYN6010. `limit: n` caps the scope's direct children alive at once (running or parked) at `n` (a constant below 1 is BYN6011, a dynamic one traps), and `spawn` parks the parent at the cap. A dropped `Task<T>` cancels nothing.
3. **Borrows across fibers (R2, R9).** Children may borrow the parent's locals. While a child holds `ref` to a local (an argument or the receiver of `spawn obj.method()`), the parent and siblings may not use it (BYN3220, and BYN3006 for a move, with a concurrency help line); while a child holds a read-only borrow, neither may mutate it (BYN3004 with the help line). A borrow lasts until the task is joined or the scope ends. A spawn that borrows a local of a block nested in the scope is BYN3002 with the help line. In phase 1 a channel item may not hold a borrowed reference (BYN3217, now live).
4. **Child arenas (R2).** Each child allocates its temporaries from its own arena, freed when the child ends; its result or error payload is copied into the parent's allocator at join.
5. **Cancellation (R6, D3).** Cancellation unwinds a fiber at its next suspend point, running `defer`, bare `defer failing` and `defer canceling` bodies in reverse registration order. `defer failing (e) { … }` runs only on failure. `defer canceling` runs only on cancellation, is allowed in functions that do not fail, and cannot `try` (BYN2601). Cancellation is not an error value: it is in no `fails` list, passes through every `catch`, and ends only at the boundary of the canceled scope.
6. **`CancelSource` (R6b, D2).** `CancelSource()` (`uses alloc`) makes a `unique` source; `src.share()` makes another handle to it (an atomic count; owner, 2026-12-04, L16). `scope(cancel: src) { … }` attaches it; `src.cancel()` cancels that scope without failing it, and control continues after the block. `src.isCanceled` says a cancel was requested. A canceled source stays canceled: attaching it again cancels the new scope at once. A cancel of an enclosing scope pending at the same time continues outward.
7. **Deadlines (R5).** `timeout: d` (a `Duration`) and `until: t` (an `Uptime`) cancel the scope and fail it with `DeadlineError.exceeded`; `d <= 0` or a past `t` cancels at once; with both, the earlier wins; a child's earlier failure wins over the deadline; with `cancel:` too, a source cancel ends the scope normally. `union error DeadlineError { exceeded }` is in the scope's set only when one of the two options is given. Neither needs `clock`.
8. **`shield` (R7).** `shield(timeout: d) { }` (default 5 s) delays a pending cancel to its end; an explicit shield always has `DeadlineError` in its set. At timeout its region is canceled: a pending cancel continues outward, otherwise the shield fails with `DeadlineError.exceeded`. A nested shield is capped at the enclosing one's remaining time. Every `defer` body that can suspend runs as an implicit shield (default 5 s) whose timeout counts only while a cancel is pending; it never adds `DeadlineError`; a panic unwind gets no grace; when the grace runs out the rest of that body is abandoned and the next `defer` runs with its own.
9. **`Fiber` (R8).** `Fiber.yieldNow()`, `Fiber.sleep(for: d)` and `Fiber.checkCanceled()` are suspend points with `suspend`; `Fiber.checkCanceled()` unwinds on a pending cancel, and the pure `Fiber.isCanceled()` returns whether one is pending without unwinding (owner, 2026-12-04, L15). `Fiber.sleep(for:)` replaces §16.5's `sleep(for:)`; `sleep(until: Instant)` stays in `std.time`, outside phase 1, and becomes `Fiber.sleep(until:)` with `suspend` when it ships.
10. **Effects (R8b).** `scope`, `join`, channel `send` and `receive`, `Fiber.yieldNow`, `Fiber.sleep`, `Fiber.checkCanceled`, `Io.start`, dropping a running `Child`, the child and new stdin operations, and a suspending `defer` body have `suspend`; child operations also have `process`, stdin reads `console`. Public functions declare them (BYN6002).
11. **Channels (R9, D5, D8).** `Channel<T>.open(capacity: n)` returns a `unique` `Sender<T>` and a `unique` `Receiver<T>`; a constant `n` below 1 is BYN6011. `share()` makes another sender for the same channel; `copy()` keeps its meaning of an independent value and does not apply. `send` parks when full and fails `ChannelError.closed` when the receiver is gone; `receive` returns `T?`, parks when empty, and returns `null` once every sender is closed or dropped and the buffer is drained, so `T` may not be optional (BYN2024). `union error ChannelError { closed }`.
12. **Streamed child processes and stdin (R10, R11, D4).** `Io.start(program, args:, directory:, env:)` returns a `unique` `Child` under `Io.run`'s rules (no shell, `.bat`/`.cmd` refused on Windows, parent `PATH` and cwd lookup, BYN2786 on an `Untrusted<T>` argument); the child starts with default signal dispositions and an empty signal mask. `takeStdin()`, `takeStdout()` and `takeStderr()` split off `unique` `ChildStdin` and `ChildReader` handles; a single reader uses the combined `read(max:)`. `readLine(max:)` has a required byte cap and fails `IoError.lineTooLong` past it and `IoError.invalidUtf8` on a line that is not UTF-8; a stdin write after the child closed it fails `IoError.closed` and never raises `SIGPIPE` in the parent. `wait(move this)` returns the exit code or fails `IoError.signaled` with empty strings. Dropping a running `Child` on any exit of its owner kills its process tree and waits a bounded time; an abort kills every live child's tree. `Io.stdin.readLine(max:)` and `Io.stdin.read(max:)` read without waiting for EOF, behave the same with or without fibers (`Io.Blocking` blocks the thread, `Io.Evented` parks the fiber; owner, 2026-12-04, L17) and never set `O_NONBLOCK` on fds 0–2. The new reads return `Untrusted<…>` (owner, 2026-11-27). The chunk reads' shape waits on the plan's Needs decision 2.
13. **`Io.Blocking` and `Io.Simulated` (R12, R12b, D7).** `Io.Blocking` runs `spawn` children inline in order; a wait on another fiber that cannot complete panics at once, naming the blocked fiber and its operation: ``panic: fiber `{name}` ({file}:{line}) waits on `{operation}`, which no running fiber can complete``. A wait on the operating system blocks. `Io.Simulated` runs fibers on a deterministic single-threaded scheduler with a virtual clock and panics with the same text when every fiber is parked and no timer is pending; it refuses `Io.start` and the suspending stdin reads (`IoError.unsupported`). `provide io: X { … }` runs its block under `X`; `io` joins `provide`'s handler list and BYN6007's message.
14. **Panics (R12c).** A panic in any fiber aborts the process: only `defer panicking` handlers and `Panic.handler` run; no scope catches a fiber's panic.
15. **`wasm32` (R20).** A program in which any function has `suspend`, declared or inferred, is BYN6012 on the `wasm32` target.
16. **`async` and `await` (D6).** They stay reserved; in source they are an input form, BYN1081, whose help writes `scope { spawn … }` and `join()`. BYN0012 stays for every other reserved word.
17. **Error numbers (R14).** `IoError` gains `closed` and `lineTooLong(i64 limit)` at its end, and `DeadlineError` and `ChannelError` are declared after `ParseError`. In declaration order: `IoError` 1–13 (`closed` 12, `lineTooLong` 13), `Utf8Error.invalidSequence` 14, `ParseError` 15 and 16, `DeadlineError.exceeded` 17, `ChannelError.closed` 18; user variants from 19. As §8 says, the numbers are not part of the language.
18. **Phases 2 and 3 are not in this revision.** `.perCore` workers, `ISendable`/`IShareable`, `scope(workers: .compute)`, `Mutex` guards, `AsyncMutex`, `Arc<T>`, `@threadLocal` and `@blocking` externs (spec 027 R15–R19) get their own revisions with their plans.

## Sections

- SPEC Header: `Revisions applied: 0001–0027`.
- SPEC §1: the `Async` row states `scope`/`spawn` and the three `Io` implementations.
- SPEC §2.4: the Concurrency line keeps `async await` reserved with BYN1081; the contextual words gain `scope`, `shield`, `spawn` and `canceling`.
- SPEC §5.2: `share()` beside `copy()` (D8).
- SPEC §7.6: `defer canceling`; bare `defer failing` runs on cancellation, `defer failing (e)` only on failure; the implicit `defer` shield; a panic in any fiber aborts.
- SPEC §7.7: `io:` spelled `Io.Evented(workers: 1)`, and `io` in the handler list.
- SPEC §8: decision 17's numbers; cancellation is not an error and passes every `catch`.
- SPEC §9.2: the child-arena row.
- SPEC §9.4: rule 8's fiber bullet: `Task<T>` borrows its scope; spawn borrows; BYN3217 for channel items.
- SPEC §13: rewritten as §13.1–§13.8 (decisions 1–16).
- SPEC §14: the `suspend` row; `io` as a handler name.
- SPEC §15.1: `Io.start`, the child handles and the new stdin reads with `Untrusted` results; the `IoError` numbers.
- SPEC §16.5: `Fiber.sleep(for:)` replaces `sleep(for:)`.
- SPEC §20: tests run under `Io.Simulated`'s deterministic scheduler; `provide io:`.
- SPEC §21.4: `bayan new --script` writes no `#:io` line.
- SPEC §23: the `#:io` directives and the script default `Io.Evented(workers: 1)`.
- SPEC Appendix A: `scope`/`spawn` replaces `async`/`await`; `async` and `await` are reserved with an input form.
- `docs/bayan-concurrency.md` §12: the `Io.Blocking` row names the blocked fiber and its operation (D7); the `--script` row writes no `#:io` line.
- `docs/bayan-feature-history.md`: rows under §1, §2, §5, §7, §8, §9, §13, §14, §15, §16, §20, §21, §23.
- `docs/bayan-library-tiers.md`: the `std.fiber` and `std.process` rows (plan Decision 9).
- The header docs carry `Revisions applied: 0001–0027`; `docs/DIAGNOSTICS.md` and `docs/STATUS.md` are regenerated.

## Codes

- BYN1081 `AsyncAwaitInput` (parser, `// target: 19xx input form`): "`{0}` is not Bayān; run work at once with `scope { spawn … }` and `join()`" (D6).
- BYN1082 `IoThreadedInput` (parser, `// target: 19xx input form`): "`#:io threaded` is now `#:io evented`" (R12).
- BYN1083 `UnknownIoDirective` (parser, `// target: 0xxx project`): "`#:io {0}` is not an `Io` choice; write `evented` or `blocking`" (R12).
- BYN1084 `IoDirectiveMisplaced` (driver, `// target: 0xxx project`): "`#:io` chooses the program's `Io`, so it belongs once, in the entry file" (R12).
- BYN6009 `SpawnOutsideScope` (`// target: 6xxx concurrency`): "`spawn` is allowed only inside a `scope` block" (R1).
- BYN6010 `SpawnFailureLost` (`// target: 6xxx concurrency`): "`{0}` can fail and its task is not kept, so under `.collectAll` its failure would be lost" (R3).
- BYN6011 `CountBelowOne` (`// target: 6xxx concurrency`): "`{0}` must be at least 1", for `limit:` and `capacity:` (R4, R9).
- BYN6012 `SuspendOnWasm` (`// target: 6xxx concurrency`): "`{0}` suspends, and `wasm32` has no fibers" (R20).
- BYN6013 `WorkersNotOne` (`// target: 6xxx concurrency`): "phase 1 runs one worker; write `Io.Evented(workers: 1)`" (R12).
- BYN3220 `UsedWhileFiberBorrows` (`// target: 3xxx borrows`): "`{0}` is used while the task `{1}` holds `ref` to it" (R2).
- BYN3217 goes from reserved to live, with a message about a borrowed item in `Channel<T>` (R9).
- Changed messages: BYN6007 lists `io` among the handler names (R12b); BYN2606's help points to `defer canceling` (R6); BYN2610's message names `defer canceling` (R6).
- Reused without change: BYN3002, BYN3003, BYN3004, BYN3006 (each with a concurrency help line where a spawn borrow causes it), BYN6002, BYN2024, BYN2601, BYN2786, BYN3201 (exemption only), BYN0012 (other reserved words).
- The ten new codes are `plan` rows in `docs/diagnostics-allocated.txt` until their tasks land; the message text is a draft that the task landing each code fixes with its explain page.

## Sūq files

None affected now. Sūq's `checkout`, websocket handler and file upload exercise implicit cancellation (design §10) once 0.5.0 builds it.

## Effect on work already done

- Nothing built changes with this revision. `scope`, `spawn`, `shield` and `defer canceling` do not parse, and `async`/`await` still report BYN0012, until spec 027's parser tasks land; the new text is tagged `(not in 0.4)` and is provisional under the rev 0023 rule.
- `bayan new --script` still writes `#:io threaded`, and the driver reads no `#:io` line, until spec 027 T19 and T23.
- The `IoError`, `DeadlineError` and `ChannelError` numbers change the C of every program once, when spec 027 T32 lands them (`bootstrap/` and every `tests/cases/emit/run-c.sha256` line).
- Spec 027 D7 amends design §12's "naming both"; the design document is edited in place with this revision.

## Diff

The text is applied to `docs/bayan-spec.md`, `docs/bayan-concurrency.md` §12 and `docs/bayan-library-tiers.md` in the same change as this file (spec 027 T4–T6).
