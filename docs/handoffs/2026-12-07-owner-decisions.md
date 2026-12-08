# Owner decisions and actions, 2026-12-07 (unattended session)
Status: open
Release: unscheduled
Sources: docs/bayan-progress-log.md, docs/laws/, docs/specs/027-concurrency/027-tasks.md

Each item says what was done meanwhile (the conservative option) and what you pick. Nothing here blocks the work in
flight.

## Answered (owner, 2026-12-07 evening)

- **D1 (W3A-9): crash.** `Io.Evented` panics like `Io.Simulated` when every fiber is parked with nothing to wake one.
  A new task in `027-tasks.md`, added at the wave-3 merge into `feat/027-effects`.
- **D2 (L060 counterexample): agent proposes, owner approves.** Proposal below; it compiles and runs with the wave-3
  driver (stage1 at 1812ef1bf3), and neither "must not print" line prints. It replaces the section once you approve
  it.
- **D3 (W3A-1–8, W3A-10): approved as built.**
- **D4 (w1d `ReadFile` cancel line): keep.**

Proposed L060 *Counterexample looks like* (the shape of `run/l060-catch-forms`: `switch move` splits the channel, the
sender moves into the child, the code sits in `main`):

```bayan
void sendBlocked(move Sender<i32> sender) {
    sender.send(0) catch { panic("the buffer has room") }   // fills the buffer, so the next send parks
    sender.send(1) catch {
        print("caught")       // must not print: a cancel is not an error value
    }
    print("continued")        // must not print: the unwind ends only at the scope
}

void main() {
    let src = CancelSource()
    let channel = Channel<i32>.open(capacity: 1)
    switch move channel {
        case (let sender, let receiver):
            scope(cancel: src) {
                spawn sendBlocked(move sender)
                Fiber.yieldNow()  // let the child reach the parked send
                src.cancel()
            }
    }
}
```

The `ref Sender` shape of the old text is not used: a child holding `ref` to a sender owned by the parent is not how
the proofs or any case split a channel. If you want that shape tested too, say so and it becomes a task.

## Start these ccc chats

| Branch | Handoff | Covers |
|---|---|---|
| `feat/027-w3b-stdin-child-ccc` (pushed, base a27970d19e = w3a's `T98 DONE`) | `docs/handoffs/2026-12-07-ccc-027-w3b.md` | T106–T119, T121–T122, T125 (stdin readLine, POSIX child streaming and lifetime, abort cases) |
| `feat/027-shield-ccc` (pushed, e8e8b0b7c3), if not started yet | `docs/handoffs/2026-12-07-ccc-027-shield.md` | T76 rest, T77, T78, T158 with your Q1 (a), Q4 (a) |

## Questions from ccc w3a (`feat/027-w3a-io-impls-ccc`, T93–T95, T98–T102)

The branch implemented the option named first in each item. Its handoff
(`docs/handoffs/2026-12-07-ccc-027-w3a-io-impls.md`, *Questions*) has the full text.

- **W3A-1** Deadlock panic names the spawned function and the spawn's location (`main`: its declaration; a test: its
  title line). Other pick: the location of the wait itself, which means every suspending runtime call takes a location.
- **W3A-2** Operation words in the panic: `receive`, `send`, `join`, `limit:`, `scope`, `Io.stdin`. The spec names only
  `receive`. Pick: keep these words, or give other wording.
- **W3A-3** Under `Io.Blocking`, a `spawn` whose inline child failed or was canceled returns normally; the parent sees
  the cancel at its next suspend point. Other pick: make the `spawn` itself a cancel point under Blocking.
- **W3A-4** Decision 7's refusals under `Io.Simulated` are not implemented (`Io.start` is T120, and stdin
  `read(max:)`/`readLine(max:)` have no task yet). Meanwhile a fiber parked on the OS under Simulated makes the scheduler
  wait on the OS. Pick: add a task for the stdin refusals, or fold them into w3b's T120.
- **W3A-5** Test blocks run under `Io.Simulated` only in programs that run fibers, so `Uptime.now()` in a test of a
  fiber-free program reads the real clock. Pick: accept, or require Simulated time in every test block.
- **W3A-6** `run/simulated-all-parked.test` also carries an `.exitcode` (3), beyond T100's listed files. Pick: accept.
- **W3A-7** `Io` values get a C type (`int32_t`), which changes one row of
  `emit-c/SelfhostEmitterT2Tests/Synth_MatchesCSharp` from the C# reference. Other pick: lower `Io` values only inside
  `provide io:`, leaving `let x = Io.Blocking` without valid C.
- **W3A-8** The Simulated deadlock panic is raised on the scheduler, not the stuck fiber, so that fiber's
  `defer panicking` handlers do not run (the process aborts either way). Under Blocking it is raised on the stuck fiber.
  Pick: accept the difference, or raise on the stuck fiber in both.
- **W3A-9** `Io.Evented` still ends its loop silently when every fiber is parked with nothing to wake one. Pick: keep, or
  make Evented panic like Simulated does.

## Laws branch (`feat/027-laws-enact`, proofs for L059, L060, L062, L063)

- **L060's *Counterexample looks like* does not compile** as written. That section is your text, so the agent did not
  edit it. Pick: rewrite it yourself, or let an agent propose wording for you to approve.

## w1d (T105, Windows stdin reader thread)

- The fix "cancel the reader's pending `ReadFile` before spawning a child with piped stdin" is not caught by its test on
  wlt1: with that line removed (`test/027-w1d-break-f`, 75eacd5929) the runtime part still passes. The hang the
  handoff predicts does not happen on wlt1's Windows build. Done meanwhile: the line stays (harmless, guards older
  Windows builds); a LOW in `work/todo.md`. Pick: keep the line, or drop it and its test part (f).

## Done without you (for the record)

- w2b's expected file `cli/SelfhostDefaultT1Tests/ExplainsEveryDocumentedCode-297` was stale after fix 6285519cdf
  (function values moved from BYN3217 to BYN3221); regenerated from the compiler at the w2b merge.
- The VM's 4-job suite kills `sem/SelfhostSemanticsT17Tests` builds for memory (exit 137, 8 GB VM); these classes are
  rerun at 1 job before a merge.
- `scripts/docs/check.sh` rejected `Release: 0.5.0` in five 027 ccc handoffs (VERSION is 0.4.4-dev). They now read
  `Release: unscheduled (planned for 0.5.0)`, as the 027 spec does (dbd058013e on `chore/027-w2b-merge`).
- The Linux bound of the driver's `check` (590 MB) failed at 636–637 MB. On wp1 the base driver (7902e09820) and the
  w2b driver (dbd058013e) both peak at 637 MB (3 runs each), so the growth predates w2b. Bound now 670 (637 + 5%,
  rounded up), d50198f4af. w2b is on `feat/027-effects` (wp1 T17 118/118, explain 372/372; regen 213dd77be6).
- The dev review's wp1 suite found an L023 panic (slice out of range) in every driver back to w1a: a `#:io` line
  followed by an invalid UTF-8 byte. `ioModeOf` (src/parser/decls.byn) took offsets in the decoded text, where the bad
  byte is 3 bytes long, and used them on the source. Fixed on `fix/review-2026-12-07-1` (40c5ea41f6, diag case
  `io-directive-invalid-utf8`, regen fe506bc6c3); full wp1 suite rerunning before the merge to dev.
- Both FIX1 rounds landed: laws 54ac86d16b (left open: only stale `bootstrap/`, which the regen at the merge fixes),
  w3a 446a5e3692 (left open: see FIX2 below). T95's Windows half is being run on wlt1.

## Fix rounds sent to ccc chats (about 16:25 local)

The main session messaged the "W3A IO implementations handoff" and "Laws proofs handoff" cloud chats with their review
findings. A cloud chat may hold such a message for your approval: if a chat shows one waiting, approve it; if neither
branch has a `FIX1 DONE` line by the time you read this, paste the matching block below into the chat.

### w3a (1 HIGH, 4 MEDIUM, 6 LOW)

```
HIGH | runtime/bayan-rt.c byn_io_provide_exit (~6285) | The code doesn't treat a `provide io:` block as a scope, and the emitter (lowerfiber.byn t95LowerStatements) opens no `byn_scope` for it either. Plan *Runtime* says the outer scheduler resumes "only after every fiber of the block has ended, as the block is a scope". Here the exit panics instead if a fiber is still alive or queued. | `scope { provide io: Io.Evented(workers: 1) { spawn f() } }`: the spawn goes into the enclosing outer scope but is queued on the inner scheduler. The block reaches exit before anything parks, so it panics "a fiber of a `provide io:` block outlived it" when it should wait for f. No run/ case covers spawning without a nested scope.
MEDIUM | runtime/bayan-rt.c:5437 byn_sched_wake_child_waiter | The poll/SIGCHLD loop is per thread, not per scheduler. During a `provide io: Io.Evented` block, the inner loop's poll can reap a child that an outer fiber is waiting on in a shielded kill-wait (BYN_PARK_SHIELD). It then calls `byn_sched_heap_take(f->timer.index)` on the current (inner) heap. byn_sched_unpark got the same scheduler swap for TIMER; this path didn't. | The outer fiber's timer index is applied to the inner heap. That removes an unrelated inner timer, or reads past `ntimers`, and leaves a stale timer in the outer heap that fires later for a fiber that was already woken.
MEDIUM | runtime/bayan-rt.c byn_sched_loop (~6145, `os = st->kind != BYN_IO_SIMULATED && ...`) and byn_sched_virtual_wait | Under Simulated the event loop is never polled, and the virtual wait is never called with INT64_MAX, so its fallback to byn_sched_os_wait can't run. Handoff W3A-4 says a fiber parked on the OS falls back to the poll loop; that is false. | A fiber parked on FD or CHILD under Simulated (Io.start / child pipe reads via byn_child_start with sched=true, and the stdin reads once they are wired) never wakes. Pending timers jump the virtual clock past it. With none left, byn_sched_stuck names it and panics "waits on `?`", because byn_sched_park passes op NULL. Decision 7 says these forms should fail IoError.unsupported instead.
MEDIUM | runtime/bayan-rt.c byn_io_provide_enter/exit | Deadlines armed on the outer scheduler's heap (scope `until:`/`timeout:`, shields) can't fire while a nested block runs, because the outer loop is frozen. Nothing in Questions W3A-1..9 mentions this. | `scope(timeout: 1s) { provide io: Io.Evented(workers: 1) { Fiber.sleep(for: 10s) } }` sleeps the full 10 s, which breaks R5/R8 ("deadlines bound every wait"). If the outer scheduler is Simulated, an `Uptime` read outside the block is virtual and one read inside is real, so `until:` values computed outside are meaningless inside.
MEDIUM | docs/specs/027-concurrency/027-tasks.md T95 | Ticked, but the done-when includes "Windows converts the thread only when IsThreadAFiber() is false", and the handoff says Windows was not run. | The Windows path (enter at 6261, ConvertFiberToThread at 6297 after byn_fiber_create converted the thread at 5127) has never been compiled or run, so a Windows-only defect would ship under a ticked task.
LOW | src/emitter/cprint/program.byn (testFiber, `cc.runsFibers`) | Every test block in a program that runs fibers now runs on a 1 MiB fiber stack (BYN_FIBER_STACK, bayan-rt.c:4893) instead of the thread stack. | Deeply recursive test blocks in such programs now overflow into the guard page and crash, where they passed before.
LOW | runtime/bayan-rt.c byn_io_provide_exit (byn_sched_live_link at exit) | The entering fiber is relinked at the tail of the outer live list. | That breaks "oldest first", so a later deadlock panic can name a younger fiber than the one W3A-1 describes.
LOW | runtime/bayan-rt.c byn_sched_run_io | It doesn't reset `live_first/live_last/head/virtual_now` between runs. Fibers left parked when an Evented loop ends (W3A-9) stay on the outermost live list. | A second run_io on the same thread (runtime/tests drivers) can name a stale fiber from the previous run in a deadlock panic.
LOW | runtime/bayan-rt.c:6218 et seq., new panics ("a fiber of a `provide io:` block outlived it", "the fibers of a `provide io:` block stopped before the block ended", "exit of a `provide io:` block from another fiber") | These panic texts can be reached from user code (see the HIGH finding) but have no run/ case. | Regressions in them would go unnoticed.
LOW | tests/cases/run/blocking-sleep.byn:29,35 | It asserts wall-clock bounds (`< 500ms`). | On an overloaded CI host (as this machine is said to be) the case can fail when nothing is wrong.
LOW | tests/cases/emit-c/.../Synth_MatchesCSharp/expected.sections | The expected output was edited to diverge from C# (W3A-7). | The test name says it checks parity with C#, and this row no longer does, so the test asserts something different from what its name claims.
```

### laws (0 HIGH, 4 MEDIUM, 2 LOW; the 4th MEDIUM, stale bootstrap, is fixed by the regen at merge)

```
MEDIUM | tests/cases/run/l060-nested-scopes.byn:79-80 (expected output `.stdout:9-13`) | In the `both` round, two `cancelLater` fibers each sleep 10ms. The inner one is spawned first, so its deadline is a few µs earlier. `byn_sched_run` (bayan-rt.c:6019-6027) only pops timers whose `wake <= now`. If `byn_sched_wait` returns between the two deadlines, the inner cancel runs alone. The fibers it wakes are queued ahead of the outer `cancelLater`, so the inner scope finishes normally and prints `both: after inner scope (canceled true)` / `both middle: continued`. That is valid behaviour, but it does not match the recorded `.stdout`. | The L060 gate can fail with no law violation whenever the wait returns early (timer resolution, load). The recorded output also depends on both timers firing in the same scheduler pass.
MEDIUM | docs/laws/060-cancel-caught-only-by-its-scope.md:9,42 | The law's `scope:` is `runtime/bayan-rt.c (byn_fiber_cancel, byn_scope_exit)`, but the recorded mutation is in `src/emitter/lowerexpr.byn:1454` (the cancel point after a failing call). That only shows the tests notice a `catch` swallowing the cancel. Nothing breaks the boundary logic in scope (`byn_scope_exit`'s `f->cancel && !byn_scope_cancel_is_mine(s)` at ~7218, or `byn_fiber_cancel` propagating to inner scopes). Both cases failed at line 2 because of the `catch` change, so the record does not show that `l060-nested-scopes` detects an unwind that stops at an inner scope. | The "passes through every nested inner scope ... ends at the outermost canceled scope" half of the Statement has no evidence that the proof fails when it breaks. By reading, the plain round would probably catch it, but that was not run.
MEDIUM | docs/laws/059-no-child-outlives-its-scope.md:11 | The `check:` runs only the C driver. The driver models `return`/`break`/`continue`/`try` as one call, `byn_scope_exit(&s, true)` (fiber-l059.c:114). At the runtime level those four forms are the same path, so the per-form coverage is nominal. The Statement is about source `scope` blocks left by those forms, which is the emitter's lowering. The run/ cases that cover that (`scope-return-cancels`, `scope-break-continue-try`, etc.) are listed in Proof notes but are not in the `check:`. L062's check does include its `run/scope-limit`. | If the emitter dropped `byn_scope_exit` on a `break` out of a scope, L059's gate would still pass.
MEDIUM | docs/laws/060-*.md:10, 062-*.md:10, 063-*.md:10 | These `check:` commands start with `bash scripts/ci/bootstrap-check.sh`. The handoff (Questions 1) says that script exits 1 on this branch because `bootstrap/` is stale (`bootstrap/bayan-rt.h` has 7 cancel-cell/source symbols vs 12 in `runtime/bayan-rt.h`; last regenerated at 7902e09820, w2a). So none of the three checks has ever run as written. The proofs were run with a separately built stage-1 binary. | `laws-check.js --run` fails for L060/L062/L063 on this branch, so the gate blocks the merge until `bootstrap/` is regenerated. Nobody has confirmed the commands pass verbatim.
LOW | docs/laws/060-cancel-caught-only-by-its-scope.md:21-35 | Known issue confirmed: the counterexample does not compile as written. No test or source in the repo uses `var (a, b) = ...` tuple destructuring; channel ends are always split with `switch move` (e.g. run/channel-three-senders.byn:12), and the parser's BYN1001 is `.expected`. The snippet also has top-level statements outside any function. I did not verify the BYN2783 claim for `spawn sendBlocked(ref sender)`. Impact is small because the section is prose and the gate never runs it. But the proof switched to `move Sender<i32>`, so the exact shape the owner described (a child parked while holding `ref Sender`) is untested. | The owner should rewrite the counterexample; the agent is not allowed to edit it. Until then a reader cannot reproduce the counterexample, and the `ref`-holding variant has no coverage.
LOW | docs/laws/059-no-child-outlives-its-scope.md:36 | The recorded mutation output was captured at f467f2ba69. 061d77615c later changed the driver's violation printing (cap of 5 plus a total), and the mutation was not rerun. The run aborts on `panic: switch to a finished fiber` anyway, so the driver still fails. | The cosmetic output in Proof notes may no longer match the current driver exactly.
```

### w3a FIX2 (sent about 16:40 local; 0 HIGH, 1 MEDIUM)

If the branch has no `FIX2 DONE` line when you read this, paste into the w3a chat:

> w3a FIX2: under Io.Simulated, `byn_sched_os_parks` (runtime/bayan-rt.c:6255, used at 6567, 7349, 7363) makes the
> suspending OS forms block the thread. Plan Decision 7 chose `IoError.unsupported` instead; this is a fallback for the
> unported T120 refusal. Implement the refusal for the suspending stdin reads under Simulated (or the plan's panic if no
> error path exists yet; say which in *Questions*), keep `Io.start` from blocking, add a run/ case and a fiber-io.c
> case, push, and end with `FIX2 DONE <sha>`.

This also answers W3A-4 for the stdin reads; `Io.start`'s refusal stays T120.

## Fiber guide review (Neon + Fable, claims checked by probes)

Report: `tmp/fiber-guide/fiber-guide-review.md` (sent to you; probes in `tmp/fiber-guide/probe/`). Nine decisions,
recommendation first in each:

- **A** silent exit/hang under Evented: T168 + per-scope deadlock check and fiber dump in phase 1 debug builds.
- **B** early `return` from a scope drops a child failure (ran: `got 7`): fix as a bug.
- **C** `defer failing` split (D3): `defer failing [(e)]` failure only, `defer canceling` cancel only; drop BYN6014.
- **D** `spawn` under `#:io blocking`: compile error.
- **E** 5 s `defer` cut-off (R7): never cut a body in half.
- **F** cancel at the boundary: keep today's rule for 0.5.0.
- **G** channels before 0.5.0: `let (tx, rx)` destructuring + `tryReceive`/`trySend`.
- **H** SIGINT/SIGTERM cancel the root scope; dropped child gets SIGTERM, short wait, SIGKILL.
- **I** named unjoined task under `.collectAll` (ran: failure lost): compile error, as for bare `spawn`.

Spec fix needed regardless: `bayan-spec.md` §13.7/§13.8 (lines 1811, 1816) say "process tree"; 027 R10 / Q1311 (a)
say the child alone.

## Fiber guide review, round 2 (every claim probed; conflicts resolved)

Report: `tmp/fiber-guide/fiber-guide-review-2.md` (sent), with `realworld/real-world.md` (six published C# programs
ported, both sides run) and `csharp/side-by-side.md`. 4 claims refuted (nested grace stacking at run time, tick-count
variance, `provide` as a scope, Neon's §7 use-after-move), 4 partly right, the rest hold. New decisions, recommendation
first:

- **J** event loop: `poll(2)` for 0.5.0, kqueue/epoll in phase 2, fix plan Decision 2 text (vs your 12-02
  "kqueue/epoll first").
- **K** defer grace: **answered** by Q4 (a): every `defer` gets its own 5 s grace (shield merge implements it).
  Also settles round-1 E.
- **L** `yield`: keep `Fiber.yieldNow()`; `yield` stays free for generators (spec 023 #15b, OQ8: unbuilt until the
  return type and borrow rule exist; not in 027, no date). Fix BYN1012 to say the word is reserved.
- **M** spec §13.6 `var (sender, receiver) = …` does not compile: fix the spec example now; G decides destructuring.

No decision needed: §13.7/§13.8 → R10 wording; Ctrl-C vs timeout reaching different processes is by design (Q1311 (a)).

### Round 3 (owner asked 12-07: plain language, examples; sheet `tmp/fiber-guide/fiber-decisions-r3.md`)

- **J** reopened: the 12-02 answer had two halves (kqueue/epoll; completion-shaped inner API). Built: `poll(2)` with a
  readiness API on POSIX, IOCP on Windows, so neither half holds on POSIX. Options (a) accept as built, (b) keep
  `poll` but reshape the POSIX inner API to completion before 0.5.0, (c) kqueue/epoll now. Neon and mine: (a).
- **Y** (was L): keep `Fiber.yieldNow()`; `Fiber.yield()` and bare `yield` checked and rejected for confusion with
  generator `yield x`.
- **GEN** generators before 0.5.0: possible via ccc on the fiber runtime once OQ8 is answered (return type; borrow
  rule = 027 suspend rule). The cheap fiber-backed form hides a stack allocation per loop (Principle 1). Neon
  (c) no date; mine (a) spec revision right after 0.5.0. Needs: (a)/(c) and a return-type lean.
- **M/G** destructuring: probe shows `move channel.sender` is BYN2782 too, so today channel code must nest in a
  `switch move` case. Neon and mine: build `let/var (a, b) = e` for 0.5.0; typed form `let (a, b): (i32, string)`.

### After round 3 (owner 12-07: "spec out the generators … build today"; yield research)

- **Y** closed unless you object: Fable and Neon (separately, web prior art) both keep `Fiber.yieldNow()`. Runners-up:
  `Fiber.yield()` (only if keywords become legal after `.` for another reason, e.g. C interop), `Fiber.reschedule()`
  (cleanest non-yield verb, weak familiarity). Both reject merging with `checkCanceled` (Trio had to add
  `checkpoint_if_cancelled` back) and `sleep(for: 0s)` (magic zero). Follow-ups: a spec line that `yieldNow` observes
  cancel; BYN1012 on `Fiber.yield()` to suggest `Fiber.yieldNow()`.
- **GEN** specced as `docs/specs/030-generators/` (state-machine struct, no fiber, no allocation). Needs: D1 return
  type spelling `Seq<T>` (mine) / `Iter<T>` / `Yields<T>`; D2 build now off `dev` vs after 0.5.0; D3 fallible
  generators deferred to v1.1 (mine). Neon review: `tmp/fiber-guide/gen-neon.out`.
- **w3b** review (0 HIGH, 3 MEDIUM, 3 LOW): fix criteria pushed to `feat/027-w3b-stdin-child-ccc`
  (`docs/handoffs/2026-12-07-w3b-fix-criteria.md`). Its open questions, with the reviewer's view:
  - W3B-1 (Q1312) `Io.stdin.read(to: Untrusted<Span<u8>>)` label clash: reviewer (c) new label `read(into:)`.
  - W3B-2 T108 trap checked in the emitter: keep.
  - W3B-3 no cancel point after a `Child` drop: add one on the normal exit path.
  - W3B-4 `Child` in an optional/field/collection never dropped: needs its own task (breaks "a child never outlives
    its owner").
  - W3B-5 slow-group tests need the driver: fine; CI must set `BAYAN_EXE`.

### LAWS: register review (Neon, 2026-12-07, `tmp/laws-review/neon.out`)

Neon's verdict: too many for what they guard. 54 enacted laws, many of them re-run CI goldens or C#-era parity, while
effects, borrows and deep-input recursion have no law. Neon's target: 33 enacted now, 42 once 027 and the new ones
enact. Checked by me: 17 laws still name deleted `csharp/…` paths in `scope:` (so "run touched laws" misses them);
L004/L011/L014 name `bootstrap-check.sh` as their proof; L018's child-in-parent clause is printed, not asserted; L023's
`random/07899.byn` SIGSEGV is recorded in the law file.

| # | Change | Neon | Me |
|---|---|---|---|
| LW1 | Fix `scope:`/`proof:` paths on 17 laws (mechanical, no statement change) | do | do; I will unless you object |
| LW2 | Retire C#/.NET-oracle laws L001, L017, L022, L024, L026, L044, L020 (CI goldens and editor-gate already cover them) | retire | retire; L043 to weekly ddc only |
| LW3 | Merge same-file families: L040+41+42, L066+67+68, L070+71, L053→54, L055+56, L049+50; L048 retire; L016→L003 | merge | merge these |
| LW4 | Merge the no-panic family L002/L018/L023/L025 into one with a stage selector | merge | **keep separate**: one law per stage keeps "touched laws" cheap and a failure names the stage |
| LW5 | Strengthen weak proofs: L054 (floor passes as rounded), L058 (check the clock call, not only the `#if`), L011, L038, L021, L004 positive half, L008/L012/L013 lost ASan/-Werror | do | do, as one task per law |
| LW6 | New laws: L073 effect soundness, L074 memory bounds (memory-gate), L075 borrow soundness, L076 deep-input recursion, L077 `fails`/`requires` | add all 5 | add L073, L075, L076 now; L074 is the release gate already (law = nightly), L077 after 027 |
| LW7 | Merge gate ≤ 30 s/law; L027, L046 sweep, L049, L069, full fuzz tiers nightly; build stage 1 once per laws run | do | do; the stage-1-once fix is the biggest win |
| LW8 | L025/L046/L047 test with `HEAD` not `dev`'s pinned bayan | change default | keep `dev` pinned (decision T2: a broken compiler cannot disable its own gate); set `PINNED_BAYAN_REF=HEAD` only when gating a long-lived branch like `feat/027-effects` |

Statements are yours: rewording, retiring and merging are owner edits; I draft them on a branch once you pick.

### LAWS: applied (owner 12-07: "reword and retire the ones necessary and then have Neon double check")

Merged to dev at 6ba78823d6 (`docs/laws-register-1207`). Register now: 37 enacted, 3 proposed, static check holds.

- Retired (17), each folded into the law named in its file or covered by CI goldens: L001 L016 L017 L020 L022 L024
  L026 L041 L042 L044 L048 L050 L053 L056 L067 L068 L071.
- Reworded to carry the merged families: L003 (+L016), L040 (+41, 42), L049 (+50), L054 (+53), L055 (+56), L066
  (+67, 68), L070 (+71). LW1 paths fixed on 17 laws. LW4 kept separate, LW8 kept `dev` pinned, per my picks above.
- Neon re-check: 3 fixes asked (L070 scope, L074 StrBuf example, L074 codes), all applied.
- The merged laws' `check:` lines all pass on wp1 at 60b50347b1: L003 154 s, L040 29 s, L049 186 s, L054 1 s,
  L055 14 s, L066 147 s, L070 36 s. BAYAN_LAWS_LEFT ids L043 L004 L011 L014 are enacted.
- **Your action:** read and enact (`status: enacted`) or edit L073 effect soundness, L074 borrow and mutability
  soundness, L075 bounded input nesting (`docs/laws/073-075`). L075 has no depth cap in the code yet; enacting it
  makes it an open law until the cap lands.
- Left as todo lines: LW5 weak proofs, LW7 runtime split, L004/L014 dedicated proofs, the stale L001/L017 comment
  in laws-nightly.yml.

### L058: the clock law and simulated time collide (feat/027-effects)

**What happens.** L058 says `byn_uptime_now` reads exactly one OS clock per platform. Spec 027 R12b needs
`Uptime.now()` to read the scheduler's fake clock when a test runs under `Io.Simulated`, so `scope(until: Uptime.now()
+ d)` and `Fiber.sleep` agree. The 027 runtime now has three per-OS `byn_uptime_os` (same clocks as the law) and one
`byn_uptime_now` that returns the fake clock under `Io.Simulated`, else `byn_uptime_os()`. The L058 check fails on
feat/027-effects.

| Option | What it means | Cost |
|---|---|---|
| (a) amend L058 | the per-OS rule moves to `byn_uptime_os`; `byn_uptime_now` may return the simulated clock or `byn_uptime_os()`, nothing else | your statement edit; check script counts both functions |
| (b) keep text, emitter picks the symbol | compiler calls a different function under `Io.Simulated` | breaks for indirect calls (`provide io:` is dynamic), so it needs a runtime check anyway |
| (c) keep text, copy the check 3× | three `byn_uptime_now`, each with the fake-clock branch inline | passes the script but breaks "reads one clock and no other" |

**Neon: (a).** Mine: **(a)**. Neon's replacement for the statement's second sentence:

> On the allowlisted targets `byn_uptime_os` reads exactly one clock each and no other (`clock_gettime(CLOCK_BOOTTIME,
> …)` under `__linux__`, `mach_continuous_time` under `__APPLE__`, `QueryInterruptTimePrecise` under `_WIN32`), and
> `byn_uptime_now` returns either the scheduler's virtual clock under `Io.Simulated` or `byn_uptime_os()`; neither has
> a definition outside those three guards.

The Counterexample section names `byn_uptime_now` too and changes with it. **Your action:** pick (a)/(b)/(c); on (a)
I update `scripts/ci/uptime-guard-check.sh` and its test on feat/027-effects. Until then L058 fails there (not on dev).

### 027: T79 still open

The shield merge ticked T76–T78 and T158, but no `defer-shield-grace-expires` case exists. T79 stays `[ ]`; it goes to
the next 027 writer wave.

### 027: dev sync queued (no action needed)

feat/027-effects needs dev merged in to clear L025/L046/L047. 15 conflicts, resolutions written
(`tmp/027/dev-sync-criteria.md`, run with `bash tmp/027/dev-sync-launch.sh`). Both branches had claimed BYN1085: dev
keeps it (bare imported type lint); 027's "`spawn` takes a call" moves to BYN1086 before 027 is released, so no user
ever sees the old number. Running now as a remote Claude on wp1 (the local writer could not run `git merge`).

The merge hit a second clash: dev's revision 0028 reserves BYN6014 (`ParameterEffectNotDeclared`), which 027 uses for
"`defer failing` skips cancel". I kept dev's reservation and moved 027's code to the next free 60xx (expected BYN6015),
again before release. Your fiber-review decision **C** (split `defer failing` / `defer canceling`) would delete that
diagnostic; if you pick C, the renumbered code goes with it.

### Worktree cap (needs your number)

You asked for a per-project limit. Worktrees are created in four places (`git worktree add`, `worker.js`, the
EnterWorktree tool, ccc), so the cap needs two checks: the git guard refuses `git worktree add` and `worker.js` refuses a
new writer worktree once a repo has N, each printing the cleanup command. Proposed N = 40. **Your action:** reply with
N; it is a change to `~/.claude` (global), so it waits for you.
